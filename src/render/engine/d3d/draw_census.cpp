#include "draw_census.h"

#include <cstdlib>
#include <rex/cvar.h>
#include <rex/logging.h>

namespace fuse::engine::d3d
{
  Census &ThreadCensus()
  {
    thread_local Census census;
    return census;
  }

  void NotePlan(const DrawPlan &p, bool indexed, Guard guard)
  {
    // One example per kind/guard on each host thread; no per-draw logging.
    thread_local std::array<bool, static_cast<size_t>(Guard::kCount) * 2> logged{};
    const auto key = static_cast<size_t>(guard) * 2 + size_t(indexed);
    if (logged[key])
      return;
    logged[key] = true;
    REXLOG_INFO("Fuse D3D sample: indexed {}; guard {}; device {:08X}; device alignment {}; "
                "captured index object {:08X}; captured cursor {:08X}",
                indexed, GuardName(guard), p.device, p.device & 15, p.index_buffer, p.cursor);
  }

  bool Report(Census &c, const char *mode, bool disabled)
  {
    const auto now = std::chrono::steady_clock::now();
    if (!c.calls)
      return false;
    const int interval = std::atoi(rex::cvar::GetFlagByName("frame_stats_interval").c_str());
    if (now - c.start < std::chrono::seconds(interval > 0 ? interval : 5))
      return false;
    REXLOG_INFO("Fuse D3D draw: mode {}; calls {}; indexed {}; eligible {}; verified {}; mismatches {}; "
                "replaced {}; verified indexed {}; replaced indexed {}; original words {}; emitted words {}; "
                "samples {}; plan us {:.3f}; original us {:.3f}; disabled {}",
                mode, c.calls, c.indexed, c.guards[0], c.verified, c.mismatches, c.replaced,
                c.verified_indexed, c.replaced_indexed, c.words, c.emitted, c.samples,
                c.samples ? c.plan_us / c.samples : 0, c.samples ? c.original_us / c.samples : 0, disabled);
    for (size_t i = 1; i < c.guards.size(); ++i)
      if (c.guards[i])
        REXLOG_INFO("Fuse D3D guard: {} {}", GuardName(static_cast<Guard>(i)), c.guards[i]);
    c = {};
    c.start = now;
    return true;
  }
} // namespace fuse::engine::d3d
