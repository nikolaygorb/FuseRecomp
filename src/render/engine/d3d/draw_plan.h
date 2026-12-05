#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

struct PPCContext;

namespace fuse::engine::d3d
{
  enum class Guard : uint32_t
  {
    kAccepted,
    kDevice,
    kDeviceAlignment,
    kRecording,
    kQuery,
    kSplit,
    kShader,
    kFetch,
    kClip,
    kSpecialState,
    kIndexBuffer,
    kIndexAlignment,
    kRing,
    kEncoding,
    kCount
  };
  const char *GuardName(Guard guard);

  // Pure snapshot: no guest writes, no original calls, no consumer submission.
  struct DrawPlan
  {
    std::array<uint32_t, 2560> storage;
    std::array<uint64_t, 5> dirty;
    uint32_t device = 0, cursor = 0, index_buffer = 0;
    size_t size = 0;
    std::span<const uint32_t> words() const { return {storage.data(), size}; }
  };

  Guard BuildPlan(const PPCContext &ctx, const uint8_t *base, bool indexed, DrawPlan &plan);
  // Original call ran once. Compare the exact bytes and consumed dirty masks.
  bool Verify(const DrawPlan &plan, const uint8_t *base, uint32_t &first_difference);
  // Copy all words first, then commit the dirty masks and cursor. Caller must
  // have reserved the entire contiguous region without invoking Kick.
  void Publish(const DrawPlan &plan, uint8_t *base, std::span<const uint32_t> words);
} // namespace fuse::engine::d3d
