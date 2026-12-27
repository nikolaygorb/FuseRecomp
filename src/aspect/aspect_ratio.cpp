// aspect_ratio.cpp - see aspect_ratio.h.
#include "aspect_ratio.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string_view>
#include <unordered_map>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/ui/display_aspect.h>

#include "../render/engine/device_layout.h"
#include "../render/engine/shader_container.h"

REX_EXTERN(__imp__sub_82AB5248);  // D3D SetViewport(device, f1 x, f2 y, f3 width, f4 height, f5 min z, f6 max z)
REX_EXTERN(__imp__sub_82888158);  // Projection (f1 near, f2 far, f3 fov x, f4 aspect) of sub_826A8320's view

namespace
{
  namespace display_aspect = rex::ui::display_aspect;
  using fuse::engine::Be32;
  using fuse::engine::BeF32;
  using fuse::engine::PutBe32;

  // The shape the 2D (Scaleform movies, Bink) is made for.
  constexpr double kFlatAspect = 16.0 / 9.0;
  constexpr double kMaxFov = 3.1;  // Below the projection's own limit (3.1384 -> 135 degrees).

  // The renderer (filled by sub_8288D0D0): +0 the back buffer's width (1152), +1192 the shape
  // the game draws for: 16:9 by XGetVideoMode's widescreen flag (4:3 without), times 720 / 704
  // for a 720-line video mode, whose 704-line back buffer the console showed unscaled.
  constexpr uint32_t kRenderer = 0x833E3DF8;
  constexpr uint32_t kRendererWidth = kRenderer + 0, kRendererAspect = kRenderer + 1192;

  // D3D device, as SetViewport sub_82AB5248 uses it.
  constexpr uint32_t kViewportDirtyWord = 20;           // Low word of the 64-bit dirty mask at + 16.
  constexpr uint32_t kViewportDirty = 0x07E00000;        // PA_CL_VPORT_XSCALE .. ZOFFSET.
  constexpr uint32_t kVportXScale = 10504, kVportXOffset = 10508;
  constexpr uint32_t kViewportX = 13024, kViewportClampedWidth = 13032;  // Floats.
  constexpr uint32_t kTilingFlags = 11068;               // Byte: 0x10 tiling, 0x20 tiling if surfaces match.
  constexpr uint32_t kSurfaces = 12816, kTilingSurfaces = 13104;  // 4 colour + depth.
  constexpr uint32_t kTilingWidth = 13556;
  constexpr uint32_t kSurfaceSize = 36;                  // Width - 1 in bits 18-31.
  // PA_CL_CLIP_CNTL (register 0x2204, flushed with the same dirty word as the viewport).
  constexpr uint32_t kClipControl = 10564, kClipDirty = 0x80, kClipDisable = 1u << 16;

  uint32_t LoadGuest32(const uint8_t *base, uint32_t address) { return Be32(base + address); }

  // --- The request, applied at Swap. ---
  std::atomic<double> frame_aspect{0.0};  // The shape frames are drawn for; 0: the game's own.
  std::atomic<float> flat_scale{1.0f};    // Width of the 2D's part of the frame (16:9 / frame).
  uint32_t applied_generation = 0;        // Render thread.
  // Until when the HUD's full-screen layers show (steady clock, nanoseconds).
  std::atomic<int64_t> wide_until{0};
  constexpr auto kWideLapse = std::chrono::seconds(1);

  int64_t Now()
  {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
  }

  // --- Which shader objects draw 2D made for 16:9. ---
  std::mutex shader_mutex;
  std::unordered_map<uint32_t, bool> flat_shaders;  // Object -> flat; only flat ones kept.
  std::atomic<uint32_t> shader_epoch{1};           // Changes whenever an entry changes.

  bool IsFlatShader(const fuse::engine::ShaderContainer &shader)
  {
    // Scaleform: vertex shaders with its transform, pixel shaders by name (PS_Scaleform_*).
    // Bink: the YCrCb -> RGB pixel shaders (PS_YCrCbToRGBNoPixelAlpha, PS_YCrCbAToRGBA).
    return (!shader.pixel && shader.Float("g_Scaleform_TransformMat") >= 0) ||
           shader.name.find("Scaleform") != std::string::npos ||
           (shader.pixel && shader.Float("g_BinkConst") >= 0);
  }

  // --- Render thread: the bound shaders and the viewport transform in the device. ---
  struct Cached
  {
    uint32_t object = 0, epoch = 0;
    bool flat = false;
  };
  struct State
  {
    uint32_t vertex_shader = 0, pixel_shader = 0;
    Cached vertex, pixel;
    bool want = false;          // The bound shaders draw flat 2D.
    bool wide = false;          // The HUD's full-screen layers show (at the last Swap).
    float written_scale = 1.0f; // The scale of the transform in the device (1: SetViewport's own).
    bool clip_ours = false;     // CLIP_DISABLE in the device is the patch's.
  } state;

  bool Flat(Cached &cache, uint32_t object)
  {
    if (!object)
      return false;
    const uint32_t epoch = shader_epoch.load(std::memory_order_acquire);
    if (cache.object != object || cache.epoch != epoch)
    {
      std::lock_guard lock(shader_mutex);
      cache = {object, epoch, flat_shaders.contains(object)};
    }
    return cache.flat;
  }

  bool BoundFlat()
  {
    return Flat(state.vertex, state.vertex_shader) || Flat(state.pixel, state.pixel_shader);
  }

  // The width SetViewport clamps the viewport to: the tiled screen's, or the bound target's.
  // 0 when no target is bound (SetViewport then writes nothing either).
  uint32_t TargetWidth(const uint8_t *base, const uint8_t *d)
  {
    const uint8_t flags = d[kTilingFlags];
    bool tiled = flags & 0x10;
    if (!tiled && (flags & 0x20))
    {
      tiled = true;
      for (uint32_t i = 0; i < 5 && tiled; ++i)
      {
        const uint32_t surface = Be32(d + kSurfaces + 4 * i);
        tiled = !surface || surface == Be32(d + kTilingSurfaces + 4 * i);
      }
    }
    if (tiled)
      return Be32(d + kTilingWidth);
    uint32_t surface = Be32(d + kSurfaces);
    if (!surface)
      surface = Be32(d + kSurfaces + 16);
    if (!surface)
      return 0;
    return ((LoadGuest32(base, surface + kSurfaceSize) >> 18) & 0x3FFF) + 1;
  }

  // The viewport transform SetViewport computed, narrowed by `scale` about the target's centre.
  void WriteViewport(uint8_t *base, uint32_t device, uint32_t width, float scale)
  {
    uint8_t *d = base + device;
    const float x = BeF32(d + kViewportX), half = BeF32(d + kViewportClampedWidth) * 0.5f;
    const float centre = float(width) * 0.5f;
    PutBe32(d + kVportXScale, std::bit_cast<uint32_t>(half * scale));
    PutBe32(d + kVportXOffset, std::bit_cast<uint32_t>(centre + (x + half - centre) * scale));
    PutBe32(d + kViewportDirtyWord, Be32(d + kViewportDirtyWord) | kViewportDirty);
  }

  // Clipping off for narrowed 2D while the HUD's full-screen layers show: the host clips to the
  // guest viewport (src/graphics/util/draw.cpp, no guard band), which would cut them at the
  // 16:9 part; without clipping only the scissor (the whole viewport, as SetViewport set it)
  // limits them. Only then: the menus hide clips just past the stage's edges.
  void SetClip(uint8_t *base, uint32_t device, bool disable)
  {
    uint8_t *d = base + device;
    const uint32_t value = Be32(d + kClipControl);
    if (disable)
    {
      if (value & kClipDisable)
        return;  // Already off (the patch's, or the game's own).
      PutBe32(d + kClipControl, value | kClipDisable);
      state.clip_ours = true;
    }
    else
    {
      if (!state.clip_ours)
        return;
      state.clip_ours = false;
      if (!(value & kClipDisable))
        return;  // Written anew meanwhile.
      PutBe32(d + kClipControl, value & ~kClipDisable);
    }
    PutBe32(d + kViewportDirtyWord, Be32(d + kViewportDirtyWord) | kClipDirty);
  }

  // Narrows flat 2D drawn to the whole frame (the back buffer's width: not Scaleform or Bink
  // drawn into a smaller texture), restores the transform for everything else.
  void Apply(uint8_t *base, uint32_t device)
  {
    if (!device)
      return;
    float scale = 1.0f;
    uint32_t width = 0;
    if (state.want)
    {
      width = TargetWidth(base, base + device);
      if (width && width == LoadGuest32(base, kRendererWidth))
        scale = flat_scale.load(std::memory_order_relaxed);
    }
    if (scale != state.written_scale)
    {
      if (!width)
        width = TargetWidth(base, base + device);
      if (width)
      {
        WriteViewport(base, device, width, scale);
        state.written_scale = scale;
      }
    }
    SetClip(base, device, state.written_scale != 1.0f && state.wide);
  }
} // namespace

namespace fuse::aspect
{
  void Update(uint8_t *base, uint32_t device)
  {
    const bool wide = Now() < wide_until.load(std::memory_order_relaxed);
    if (wide != state.wide)
    {
      state.wide = wide;
      Apply(base, device);
    }
    if (display_aspect::GetGeneration() == applied_generation)
      return;
    const auto request = display_aspect::GetRequest();
    applied_generation = request.generation;
    // Narrower shapes stay 16:9 (with bars); the HUD and the movies are made for 16:9.
    const auto ratio = display_aspect::Clamp(request.ratio, {16, 9}, {32, 9});
    display_aspect::SetTitleFrameAspect(ratio);
    const double value = ratio.valid() ? ratio.value() : 0.0;
    const float scale = value > 0.0 ? float(kFlatAspect / value) : 1.0f;
    if (value != frame_aspect.load(std::memory_order_relaxed))
    {
      if (value > 0.0)
        REXLOG_INFO("Fuse aspect: the camera draws for {}:{}, HUD, menus and movies in the centred 16:9 "
                    "part ({:.3f} of the width)",
                    ratio.x, ratio.y, scale);
      else
        REXLOG_INFO("Fuse aspect: original");
    }
    frame_aspect.store(value, std::memory_order_relaxed);
    flat_scale.store(scale, std::memory_order_relaxed);
    Apply(base, device);
  }

  void WidenProjection(uint8_t *base, double &fov_x, double &aspect)
  {
    const double frame = frame_aspect.load(std::memory_order_relaxed);
    if (!(frame > 0.0) || !(aspect > 0.0) || !(fov_x > 0.0 && fov_x < kMaxFov))
      return;
    // The view's own width factor (split-screen) times the requested shape.
    const double drawn = std::bit_cast<float>(LoadGuest32(base, kRendererAspect));
    if (!(drawn > 0.0))
      return;
    const double target = aspect * frame / drawn;
    fov_x = std::min(2.0 * std::atan(std::tan(fov_x * 0.5) * target / aspect), kMaxFov);
    aspect = target;
  }

  void OnCreateShader(uint8_t *base, bool pixel, uint32_t container, uint32_t object)
  {
    if (!container || !object)
      return;
    const uint8_t *bytes = base + container;
    const uint32_t header_bytes = Be32(bytes + 4);
    engine::ShaderContainer shader;
    const bool flat = header_bytes >= 32 && header_bytes <= 65536 &&
                      engine::ParseShaderContainer(bytes, header_bytes, shader) && shader.pixel == pixel &&
                      IsFlatShader(shader);
    std::lock_guard lock(shader_mutex);
    const auto found = flat_shaders.find(object);
    if (flat == (found != flat_shaders.end()))
      return;
    if (flat)
      flat_shaders.emplace(object, true);
    else
      flat_shaders.erase(found);
    shader_epoch.fetch_add(1, std::memory_order_acq_rel);
  }

  void OnBindShaders(uint8_t *base, uint32_t device, uint32_t vertex_shader, uint32_t pixel_shader,
                     bool set_vertex, bool set_pixel)
  {
    if (set_vertex)
      state.vertex_shader = vertex_shader;
    if (set_pixel)
      state.pixel_shader = pixel_shader;
    if (flat_scale.load(std::memory_order_relaxed) == 1.0f)
    {
      state.want = false;
      if (state.written_scale != 1.0f || state.clip_ours)
        Apply(base, device);
      return;
    }
    state.want = BoundFlat();
    Apply(base, device);
  }

  bool DrawsOverFrame(const uint8_t *base, uint32_t device)
  {
    return BoundFlat() && TargetWidth(base, base + device) == LoadGuest32(base, kRendererWidth);
  }

  float ReportWideLayers(bool shown)
  {
    wide_until.store(shown ? Now() + std::chrono::nanoseconds(kWideLapse).count() : 0,
                     std::memory_order_relaxed);
    return flat_scale.load(std::memory_order_relaxed);
  }
} // namespace fuse::aspect

// SetViewport writes the whole transform anew (unless neither a colour nor a depth target is
// bound): narrowed again while flat 2D is bound.
REX_HOOK_RAW(sub_82AB5248)
{
  const uint32_t device = ctx.r3.u32;
  const uint8_t *d = base + device;
  const bool writes = Be32(d + kSurfaces) || Be32(d + kSurfaces + 16);
  __imp__sub_82AB5248(ctx, base);
  if (!writes)
    return;
  state.written_scale = 1.0f;
  if (state.want)
    Apply(base, device);
}

// The view of sub_826A8320 (the scene camera's field of view, the renderer's aspect): it lines
// up with the scene, so it widens with it.
REX_HOOK_RAW(sub_82888158)
{
  double fov = ctx.f3.f64, aspect = ctx.f4.f64;
  fuse::aspect::WidenProjection(base, fov, aspect);
  ctx.f3.f64 = double(float(fov));
  ctx.f4.f64 = double(float(aspect));
  __imp__sub_82888158(ctx, base);
}
