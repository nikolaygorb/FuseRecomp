#include "occlusion_verify.h"

#include <array>
#include <atomic>
#include <cstring>
#include <string_view>

#include <rex/logging.h>
#include <rex/system/xmemory.h>

#include "occlusion_kernel.h"

namespace fuse::engine::occlusion
{
  namespace
  {
    constexpr uint64_t kLoggedMismatches = 16;
    constexpr uint64_t kSummaryInterval = 10000;

    std::atomic<uint64_t> checked_calls{0};
    std::atomic<uint64_t> mismatched_calls{0};

    using Slot = std::array<uint32_t, 4>;

    // Everything the kernel writes: the 64 result bytes at r7, v0-v63, r3, r4, r8, r10.
    struct State
    {
      std::array<Slot, 4> results;
      std::array<Slot, 64> v;
      std::array<uint64_t, 4> r;

      bool operator==(const State &) const = default;
    };

    uint8_t *Results(const PPCContext &ctx, uint8_t *base)
    {
      return rex::memory::GuestPtr(base, ctx.r7.u32 & ~0xFu);
    }

    State Capture(const PPCContext &ctx, uint8_t *base)
    {
      State state;
      std::memcpy(state.results.data(), Results(ctx, base), sizeof(state.results));
      std::memcpy(state.v.data(), &ctx.v0, sizeof(state.v));
      state.r = {ctx.r3.u64, ctx.r4.u64, ctx.r8.u64, ctx.r10.u64};
      return state;
    }

    void Restore(PPCContext &ctx, uint8_t *base, const State &state)
    {
      std::memcpy(Results(ctx, base), state.results.data(), sizeof(state.results));
      std::memcpy(&ctx.v0, state.v.data(), sizeof(state.v));
      ctx.r3.u64 = state.r[0];
      ctx.r4.u64 = state.r[1];
      ctx.r8.u64 = state.r[2];
      ctx.r10.u64 = state.r[3];
    }

    template <size_t N>
    void LogSlots(std::string_view name, const std::array<Slot, N> &generated, const std::array<Slot, N> &native)
    {
      for (size_t i = 0; i < N; ++i)
      {
        const Slot &g = generated[i];
        const Slot &n = native[i];
        if (g != n)
          REXLOG_WARN("Occlusion kernel check: {}{} generated {:08X} {:08X} {:08X} {:08X}, "
                      "native {:08X} {:08X} {:08X} {:08X}",
                      name, i, g[0], g[1], g[2], g[3], n[0], n[1], n[2], n[3]);
      }
    }

    void LogDifference(const State &generated, const State &native)
    {
      LogSlots("result", generated.results, native.results);
      LogSlots("v", generated.v, native.v);
      if (generated.r != native.r)
        REXLOG_WARN("Occlusion kernel check: r3 r4 r8 r10 generated {:X} {:X} {:X} {:X}, native {:X} {:X} {:X} {:X}",
                    generated.r[0], generated.r[1], generated.r[2], generated.r[3], native.r[0], native.r[1],
                    native.r[2], native.r[3]);
    }
  } // namespace

  void VerifyKernel(PPCContext &ctx, uint8_t *base, PPCFunc *generated)
  {
    const State input = Capture(ctx, base);
    RunKernel(ctx, base);
    const State native = Capture(ctx, base);
    Restore(ctx, base, input);
    generated(ctx, base);
    const State expected = Capture(ctx, base);

    const uint64_t calls = ++checked_calls;
    if (native != expected && ++mismatched_calls <= kLoggedMismatches)
      LogDifference(expected, native);
    if (calls % kSummaryInterval == 0)
      REXLOG_INFO("Occlusion kernel check: {} calls, {} differ", calls, mismatched_calls.load());
  }
} // namespace fuse::engine::occlusion
