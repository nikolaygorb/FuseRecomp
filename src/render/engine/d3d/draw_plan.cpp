#include "draw_plan.h"

#include "device_layout.h"

#include <bit>
#include <rex/graphics/register_draw_writer.h>
#include <rex/ppc/context.h>

namespace fuse::engine::d3d
{
  namespace
  {
    constexpr uint64_t Top(unsigned count) { return ~uint64_t(0) << (64 - count); }
    constexpr uint64_t kState16 = 0x1FFFFull | (0x1FFFFFull << 21) | (0xFFFFull << 42);
    constexpr uint64_t kState24 = 0x1FFFFFull << 34;
    constexpr uint64_t kState32 = (1ull << 46) - 1;

    bool Registers(rex::graphics::draw::Writer &writer, const DrawPlan &p, const uint8_t *base)
    {
      // Register groups follow the observed flush order, including redundant
      // writes. No pointer cache or cross-draw state suppression is assumed.
      const auto run = [&](uint64_t mask, unsigned rotate, unsigned count, uint32_t reg, uint32_t offset)
      {
        return writer.Registers(std::rotl(mask, int(rotate)) & Top(count), reg, 1, base + p.device + offset);
      };
      return writer.Registers(p.dirty[0], 0x4000, 16, base + p.device + 1920, 16) &&
             writer.Registers(p.dirty[1], 0x4400, 16, base + p.device + 6016, 16) &&
             run(p.dirty[2], 52, 12, 0x2200, 10548) && run(p.dirty[2], 47, 5, 0x2180, 10528) &&
             run(p.dirty[2], 6, 16, 0x2000, 10368) && run(p.dirty[2], 22, 21, 0x2100, 10444) &&
             run(p.dirty[3], 9, 21, 0x2280, 10596) && run(p.dirty[4], 18, 8, 0x2380, 10832) &&
             run(p.dirty[4], 26, 38, 0x2300, 10680);
    }

    uint32_t PhysicalIndex(uint32_t address)
    {
      // The title's XDK conversion, including the E-alias page adjustment.
      return (address & 0x1FFFFFFFu) + (((address >> 20) + 512) & 4096);
    }
  } // namespace

  const char *GuardName(Guard guard)
  {
    constexpr const char *names[] = {
        "accepted", "device", "device-alignment", "recording",    "query",           "split", "shader",
        "fetch",    "clip",   "special-state",    "index-buffer", "index-alignment", "ring",  "encoding"};
    static_assert(std::size(names) == static_cast<size_t>(Guard::kCount));
    return names[static_cast<unsigned>(guard)];
  }

  Guard BuildPlan(const PPCContext &ctx, const uint8_t *base, bool indexed, DrawPlan &p)
  {
    p.device = ctx.r3.u32;
    // Address class is not object identity: this title allocates its D3D
    // device in the SDK's 0x40000000 virtual heap. Keep alignment/overflow
    // checks, but never require the high bit on ordinary guest pointers.
    if (!GuestRange(p.device, kDeviceBytes))
      return Guard::kDevice;
    if (p.device & 15)
      return Guard::kDeviceAlignment;
    const uint8_t flags = base[p.device + kFlags];
    if (flags & 0x80)
      return Guard::kRecording;
    if (flags & 1)
      return Guard::kQuery;
    const uint32_t count = indexed ? ctx.r7.u32 : ctx.r6.u32;
    if (!count || count > 65535)
      return Guard::kSplit;
    for (unsigned i = 0; i < p.dirty.size(); ++i)
      p.dirty[i] = Load<uint64_t>(base, p.device + i * 8);
    if (p.dirty[2] & 0x1E0000)
      return Guard::kShader;
    if (p.dirty[2] & Load<uint64_t>(base, p.device + 40))
      return Guard::kSpecialState;
    if ((p.dirty[3] & 0xFFFFFFFFull) || (p.dirty[4] & (1ull << 56)))
      return Guard::kFetch;
    if (p.dirty[4] & (63ull << 49))
      return Guard::kClip;
    if ((p.dirty[2] & ~kState16) || (p.dirty[3] & ~kState24) || (p.dirty[4] & ~kState32))
      return Guard::kSpecialState;
    p.cursor = Load<uint32_t>(base, p.device + kCursor);
    const auto limit = Load<uint32_t>(base, p.device + kLimit);
    const auto threshold = Load<uint32_t>(base, p.device + kKickThreshold);
    if ((p.cursor & 3) || !GuestRange(p.cursor, 4) || p.cursor > threshold || threshold > limit)
      return Guard::kRing;

    // Address of the first emitted word; XDK cursor points at the last word.
    rex::graphics::draw::Writer writer(p.storage, p.cursor + 4);
    if (!Registers(writer, p, base) || !writer.Append(0x2102) || !writer.Append(ctx.r5.u32))
      return Guard::kEncoding;
    const auto query_index = base[p.device + kQueryIndex];
    const uint32_t viz = (base[p.device + kQueryTable + query_index] | (query_index ? 256 : 0)) & 319;
    uint32_t initiator = (count << 16) | (ctx.r4.u32 & 63);
    if (indexed)
    {
      const auto buffer = p.index_buffer = Load<uint32_t>(base, p.device + kIndexBuffer);
      if (!GuestRange(buffer, 28))
        return Guard::kIndexBuffer;
      if (buffer & 3)
        return Guard::kIndexAlignment;
      const uint32_t header = Load<uint32_t>(base, buffer);
      const bool wide = (header >> 31) != 0;
      const uint32_t address = Load<uint32_t>(base, buffer + 24) + ctx.r6.u32 * (wide ? 4 : 2);
      // Resource header bits 29-30 supply the XDK's DMA swap mode.
      const uint32_t size = (wide ? count * 2 : count) | ((header << 1) & 0xC0000000u);
      if (wide)
        initiator |= 0x800;
      const uint32_t args[] = {viz, initiator, PhysicalIndex(address), size};
      writer.Draw(args);
    }
    else
    {
      const uint32_t args[] = {viz, initiator | 0x80};
      writer.Draw(args);
    }
    p.size = writer.words().size();
    const uint64_t end = uint64_t(p.cursor) + p.size * 4;
    // Conservative: no original helper or final draw can cross its Kick
    // threshold. The whole transaction is prepared before any guest write.
    if (end > threshold || end >= limit || end > 0xFFFFFFFFull)
      return Guard::kRing;
    return writer.valid() && rex::graphics::draw::Validate(p.words()) ? Guard::kAccepted : Guard::kEncoding;
  }
} // namespace fuse::engine::d3d
