#include "draw_bridge.h"

#include "device_layout.h"
#include "draw_census.h"

#include <atomic>
#include <string>
#include <rex/cvar.h>
#include <rex/graphics/register_draw_writer.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/system/kernel_state.h>
#include <rex/system/user_module.h>
#include <rex/system/xex_identity.h>

REXCVAR_DEFINE_BOOL(fuse_d3d_draw, false, "Render/Engine",
                    "Enable the experimental draw adapter. Off uses the original producer.")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DEFINE_STRING(fuse_d3d_draw_mode, "bridge", "Render/Engine",
                      "With fuse_d3d_draw: census, verify, pm4 (host producer), bridge (ordered SDK batch).")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DEFINE_BOOL(
    fuse_d3d_draw_stats, false, "Render/Engine",
    "Draw adapter counters on the Swap thread; automatic in census/verify. Disable for FPS comparisons.")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);
REXCVAR_DEFINE_INT32(fuse_d3d_draw_sample_rate, 256, "Render/Engine",
                     "Census/verify only: time one in N draw calls, including rejected plans.")
    .range(1, 65536)
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

namespace fuse::engine::d3d
{
  namespace
  {
    enum class Mode
    {
      kOff,
      kCensus,
      kVerify,
      kPm4,
      kBridge
    };
    std::atomic<Mode> mode{Mode::kOff};
    std::string mode_name = "off";
    bool stats = false;
    uint32_t sample_rate = 256;
    std::atomic<bool> disabled{false};
    rex::system::IGraphicsSystem *graphics = nullptr;
    using Clock = std::chrono::steady_clock;
    double Micros(Clock::time_point start)
    {
      return std::chrono::duration<double, std::micro>(Clock::now() - start).count();
    }
  } // namespace

  void Initialize(rex::Runtime &runtime)
  {
    mode = Mode::kOff;
    disabled.store(false, std::memory_order_relaxed);
    mode_name = "off";
    if (REXCVAR_GET(fuse_d3d_draw))
    {
      mode_name = REXCVAR_GET(fuse_d3d_draw_mode);
      if (mode_name == "census")
        mode = Mode::kCensus;
      else if (mode_name == "verify")
        mode = Mode::kVerify;
      else if (mode_name == "pm4")
        mode = Mode::kPm4;
      else if (mode_name == "bridge")
        mode = Mode::kBridge;
      else
      {
        REXLOG_ERROR("Fuse D3D draw: unknown mode {}; using off", mode_name);
        mode_name = "off";
      }
    }
    graphics = runtime.graphics_system();
    if (mode != Mode::kOff)
    {
      rex::system::object_ref<rex::system::UserModule> module;
      if (runtime.kernel_state())
        module = runtime.kernel_state()->GetExecutableModule();
      const auto *xex = module ? module->xex_module() : nullptr;
      const auto identity = xex ? rex::runtime::ReadXexImageIdentity(*xex) : rex::PPCImageIdentity{};
      if (identity.fingerprint != 0x2C8DA5EC8F92FDD2ull || identity.page_count != 347)
      {
        REXLOG_ERROR("Fuse D3D draw: unsupported XEX identity; original path");
        disabled.store(true, std::memory_order_relaxed);
      }
    }
    if (mode == Mode::kBridge &&
        (!graphics || graphics->GetRegisterDrawProtocolVersion() != rex::graphics::draw::kVersion))
    {
      REXLOG_ERROR("Fuse D3D draw: SDK batch version {} unavailable; original path",
                   rex::graphics::draw::kVersion);
      disabled.store(true, std::memory_order_relaxed);
    }
    stats = REXCVAR_GET(fuse_d3d_draw_stats) || mode == Mode::kCensus || mode == Mode::kVerify;
    sample_rate = uint32_t(REXCVAR_GET(fuse_d3d_draw_sample_rate));
    REXLOG_INFO("Fuse D3D config: mode {}; stats {}; SDK protocol {}; disabled {}", mode_name, stats,
                graphics ? graphics->GetRegisterDrawProtocolVersion() : 0,
                disabled.load(std::memory_order_relaxed));
  }

  void DrawCall(PPCContext &ctx, uint8_t *base, bool indexed, PPCFunc *original)
  {
    const auto active = mode.load(std::memory_order_relaxed);
    if (active == Mode::kOff || disabled.load(std::memory_order_relaxed))
    {
      original(ctx, base);
      return;
    }
    auto &c = ThreadCensus();
    if (stats)
    {
      if (!c.calls)
        c.start = Clock::now();
      ++c.calls;
      c.indexed += indexed;
    }
    const bool sample = (active == Mode::kCensus || active == Mode::kVerify) && c.calls % sample_rate == 0;
    const auto start = sample ? Clock::now() : Clock::time_point{};
    DrawPlan plan;
    const auto guard = BuildPlan(ctx, base, indexed, plan);
    if (stats)
      ++c.guards[static_cast<size_t>(guard)];
    if (sample)
    {
      ++c.samples;
      c.plan_us += Micros(start);
    }
    if (stats)
      NotePlan(plan, indexed, guard);
    if (guard != Guard::kAccepted || active == Mode::kCensus || active == Mode::kVerify)
    {
      const auto original_start = sample ? Clock::now() : Clock::time_point{};
      original(ctx, base);
      if (sample)
        c.original_us += Micros(original_start);
      if (guard == Guard::kAccepted && active == Mode::kVerify)
      {
        uint32_t difference;
        ++c.verified;
        c.verified_indexed += indexed;
        if (!Verify(plan, base, difference))
        {
          ++c.mismatches;
          disabled.store(true, std::memory_order_relaxed);
          REXLOG_ERROR("Fuse D3D verify mismatch: indexed {}; device {:08X}; cursor {:08X}; word {} "
                       "(0: cursor/dirty state); adapter disabled for this process",
                       indexed, plan.device, plan.cursor, difference);
        }
      }
      return;
    }
    std::array<uint32_t, 2562> encoded;
    auto words = plan.words();
    if (active == Mode::kBridge)
    {
      const auto count = rex::graphics::draw::Encode(words, encoded);
      // Bridge overhead can use two extra words; reserve independently before
      // ANY mutation. An unsupported/oversized batch still runs the original.
      if (!count || uint64_t(plan.cursor) + count * 4 > Load<uint32_t>(base, plan.device + kKickThreshold) ||
          uint64_t(plan.cursor) + count * 4 >= Load<uint32_t>(base, plan.device + kLimit))
      {
        original(ctx, base);
        return;
      }
      words = {encoded.data(), count};
    }
    Publish(plan, base, words);
    if (stats)
    {
      ++c.replaced;
      c.replaced_indexed += indexed;
      c.words += plan.size;
      c.emitted += words.size();
    }
  }

  void OnSwap()
  {
    const auto active = mode.load(std::memory_order_relaxed);
    if (active == Mode::kOff)
      return;
    const bool reported =
        stats && Report(ThreadCensus(), mode_name.c_str(), disabled.load(std::memory_order_relaxed));
    // Query rejection only for the bridge, once per frame (never per draw).
    if (active == Mode::kBridge && graphics)
    {
      uint64_t values[3]{};
      if (graphics->QueryRegisterDrawStats(values, 3))
      {
        if (reported)
          REXLOG_INFO("Fuse D3D SDK: consumed {}; completed {}; rejected {}", values[0], values[1],
                      values[2]);
        if (values[2] && !disabled.exchange(true))
          REXLOG_ERROR("Fuse D3D bridge: SDK rejected {} batches; adapter disabled", values[2]);
      }
    }
  }

  void Shutdown()
  {
    const auto previous = mode.exchange(Mode::kOff, std::memory_order_relaxed);
    if (graphics && previous == Mode::kBridge)
    {
      uint64_t values[3]{};
      if (graphics->QueryRegisterDrawStats(values, 3))
        REXLOG_INFO("Fuse D3D SDK: consumed {}; completed {}; rejected {}", values[0], values[1], values[2]);
    }
  }
} // namespace fuse::engine::d3d
