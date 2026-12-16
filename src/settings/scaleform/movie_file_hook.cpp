#include "generated/default/fuserecomp_pch.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/xmemory.h>

#include "movie_patch.h"

REXCVAR_DEFINE_BOOL(fuse_pc_settings_menu, true, "Debug",
                    "PC SETTINGS in the game's Settings screen, EXIT GAME in the main menu and the "
                    "mouse in the menus (read when a menu movie loads)");

REX_EXTERN(__imp__sub_827FF600); // OpenFile(opener, path) -> GFile
REX_EXTERN(__imp__sub_827FEF80); // ScaleformMemoryFile::Read(file, buffer, size)
REX_EXTERN(__imp__sub_827FF0B8); // ScaleformMemoryFile::Close(file)
REX_EXTERN(__imp__sub_827FF440); // ScaleformMemoryFile::~ScaleformMemoryFile(file, flags)
REX_EXTERN(__imp__sub_827FEC50); // ScaleformFile::Read(file, buffer, size)
REX_EXTERN(__imp__sub_827FE9B8); // ScaleformFile::Close(file)
REX_EXTERN(__imp__sub_827FF320); // ScaleformFile::~ScaleformFile(file, flags)

namespace
{
  struct Layout
  {
    uint32_t vtable, length, position;
  };
  constexpr Layout kMemoryFile{0x820A2400, 16, 24}; // length: u64
  constexpr Layout kStreamFile{0x820A23B0, 156, 176}; // length: u32
  constexpr uint32_t kMemoryData = 12;
  constexpr uint64_t kMovieLimit = 16 * 1024 * 1024;

  using Movie = std::shared_ptr<const std::vector<uint8_t>>;

  std::mutex mutex;
  // Open files serving a patched movie.
  std::unordered_map<uint32_t, Movie> files;
  // By path, once: the packages are read-only. nullptr: not a menu movie.
  std::unordered_map<std::string, Movie> movies;

  std::vector<uint8_t> GuestBytes(const uint8_t *data, size_t length)
  {
    return {data, data + length};
  }

  // A movie file's bytes as they are in the package; empty when it can't be a menu movie.
  std::vector<uint8_t> Original(PPCContext &ctx, uint8_t *base, uint32_t file, const Layout &layout)
  {
    if (layout.vtable == kMemoryFile.vtable)
    {
      const uint32_t data = REX_LOAD_U32(file + kMemoryData);
      const uint64_t length = REX_LOAD_U64(file + layout.length);
      if (!data || length < 16 || length > kMovieLimit || std::memcmp(REX_RAW_ADDR(data), "FWS", 3) != 0)
        return {};
      return GuestBytes(REX_RAW_ADDR(data), size_t(length));
    }

    // Read it through the file itself, from the start, and leave it at the start.
    const uint32_t length = REX_LOAD_U32(file + layout.length);
    if (length < 16 || length > kMovieLimit)
      return {};
    auto *runtime = rex::Runtime::instance();
    auto *memory = runtime ? runtime->memory() : nullptr;
    const uint32_t buffer = memory ? memory->SystemHeapAlloc(length) : 0;
    if (!buffer)
      return {};
    const auto read = [&](uint32_t size)
    {
      rex::CallFrame frame(ctx);
      REX_STORE_U64(file + layout.position, 0);
      frame.ctx.r3.u64 = file;
      frame.ctx.r4.u64 = buffer;
      frame.ctx.r5.u64 = size;
      __imp__sub_827FEC50(frame.ctx, base);
      REX_STORE_U64(file + layout.position, 0);
      return frame.ctx.r3.u32 == size;
    };
    std::vector<uint8_t> bytes;
    // The header first: only uncompressed SWF of this length are read whole.
    const auto *header = REX_RAW_ADDR(buffer);
    if (read(8))
    {
      const uint32_t declared = header[4] | header[5] << 8 | header[6] << 16 | uint32_t(header[7]) << 24;
      if (std::memcmp(header, "FWS", 3) == 0 && declared == length && read(length))
        bytes = GuestBytes(header, length);
    }
    memory->SystemHeapFree(buffer);
    return bytes;
  }

  void Forget(uint32_t file)
  {
    std::lock_guard lock(mutex);
    files.erase(file);
  }

  // Read(file, buffer, size) of a file serving a patched movie; false for the others.
  bool Serve(PPCContext &ctx, uint8_t *base, const Layout &layout)
  {
    const uint32_t file = ctx.r3.u32;
    Movie movie;
    {
      std::lock_guard lock(mutex);
      const auto found = files.find(file);
      if (found == files.end())
        return false;
      movie = found->second;
    }
    const uint64_t position = std::min<uint64_t>(REX_LOAD_U64(file + layout.position), movie->size());
    const uint64_t count =
        std::min<uint64_t>(uint64_t(std::max(ctx.r5.s32, 0)), movie->size() - position);
    std::memcpy(REX_RAW_ADDR(ctx.r4.u32), movie->data() + position, size_t(count));
    REX_STORE_U64(file + layout.position, position + count);
    ctx.r3.u64 = count;
    return true;
  }
} // namespace

REX_HOOK_RAW(sub_827FF600)
{
  const uint32_t path_address = ctx.r4.u32;
  __imp__sub_827FF600(ctx, base);
  const uint32_t file = ctx.r3.u32;
  if (!file || !path_address)
    return;
  const uint32_t vtable = REX_LOAD_U32(file);
  const Layout *layout = vtable == kMemoryFile.vtable   ? &kMemoryFile
                         : vtable == kStreamFile.vtable ? &kStreamFile
                                                        : nullptr;
  if (!layout)
    return;
  const auto *chars = reinterpret_cast<const char *>(REX_RAW_ADDR(path_address));
  const std::string path(chars, strnlen(chars, 260));

  Movie movie;
  bool known = false;
  {
    std::lock_guard lock(mutex);
    if (const auto found = movies.find(path); found != movies.end())
    {
      movie = found->second;
      known = true;
    }
  }
  if (!known)
  {
    // The menus' PC Settings (fuse_pc_settings_menu), and the HUD's full-screen layers on
    // screens wider than 16:9 (src/aspect; nothing changes at 16:9).
    const auto original = Original(ctx, base, file, *layout);
    auto patched = REXCVAR_GET(fuse_pc_settings_menu) ? fuse::settings::scaleform::PatchMenuMovie(original)
                                                      : std::vector<uint8_t>{};
    const char *kind = "menu";
    if (patched.empty())
    {
      patched = fuse::settings::scaleform::PatchHudMovie(original);
      kind = "HUD";
    }
    if (!patched.empty())
    {
      REXLOG_INFO("Scaleform: patched {} movie {} ({} bytes)", kind, path, patched.size());
      movie = std::make_shared<const std::vector<uint8_t>>(std::move(patched));
    }
    std::lock_guard lock(mutex);
    movies.emplace(path, movie);
  }
  if (!movie)
    return;
  if (layout == &kMemoryFile)
    REX_STORE_U64(file + layout->length, movie->size());
  else
    REX_STORE_U32(file + layout->length, uint32_t(movie->size()));
  REX_STORE_U64(file + layout->position, 0);
  std::lock_guard lock(mutex);
  files[file] = std::move(movie);
}

REX_HOOK_RAW(sub_827FEF80)
{
  if (!Serve(ctx, base, kMemoryFile))
    __imp__sub_827FEF80(ctx, base);
}

REX_HOOK_RAW(sub_827FEC50)
{
  if (!Serve(ctx, base, kStreamFile))
    __imp__sub_827FEC50(ctx, base);
}

REX_HOOK_RAW(sub_827FF0B8)
{
  Forget(ctx.r3.u32);
  __imp__sub_827FF0B8(ctx, base);
}

REX_HOOK_RAW(sub_827FF440)
{
  Forget(ctx.r3.u32);
  __imp__sub_827FF440(ctx, base);
}

REX_HOOK_RAW(sub_827FE9B8)
{
  Forget(ctx.r3.u32);
  __imp__sub_827FE9B8(ctx, base);
}

REX_HOOK_RAW(sub_827FF320)
{
  Forget(ctx.r3.u32);
  __imp__sub_827FF320(ctx, base);
}
