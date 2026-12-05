#pragma once

#include "draw_plan.h"

#include <chrono>

namespace fuse::engine::d3d
{
  // Per submitting host thread. Swap reports its own draw stream, so no
  // contended atomic counter/lock is introduced on the draw hot path.
  struct Census
  {
    std::array<uint64_t, static_cast<size_t>(Guard::kCount)> guards{};
    uint64_t calls = 0, indexed = 0, verified = 0, mismatches = 0, replaced = 0;
    uint64_t verified_indexed = 0, replaced_indexed = 0;
    uint64_t words = 0, emitted = 0, samples = 0;
    double plan_us = 0, original_us = 0;
    std::chrono::steady_clock::time_point start{};
  };
  Census &ThreadCensus();
  void NotePlan(const DrawPlan &plan, bool indexed, Guard guard);
  bool Report(Census &census, const char *mode, bool disabled);
} // namespace fuse::engine::d3d
