#include <atomic>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/ppc/intrinsics.h>

#include "occlusion_kernel.h"
#include "occlusion_verify.h"

REXCVAR_DEFINE_BOOL(fuse_occlusion_native, true, "Performance",
                    "Native per-vertex occlusion kernel: the same results as the generated one "
                    "with fuse_vec_estimate_host, in host registers. false: the generated kernel (A/B runs)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_INT32(fuse_occlusion_check, 0, "Debug",
                     "Check the native occlusion kernel against the generated one every N calls on "
                     "each thread and log differences (0 = off)")
    .range(0, 1000000)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_82816FC8);

namespace
{
  bool CheckDue()
  {
    const int32_t interval = REXCVAR_GET(fuse_occlusion_check);
    if (interval <= 0)
      return false;
    thread_local int32_t calls = 0;
    if (++calls < interval)
      return false;
    calls = 0;
    return true;
  }
} // namespace

REX_HOOK_RAW(sub_82816FC8)
{
  if (!REXCVAR_GET(fuse_occlusion_native) || !rex::ppc::vec_estimate_host.load(std::memory_order_relaxed))
  {
    __imp__sub_82816FC8(ctx, base);
    return;
  }

  if (CheckDue())
    fuse::engine::occlusion::VerifyKernel(ctx, base, __imp__sub_82816FC8);
  else
    fuse::engine::occlusion::RunKernel(ctx, base);
}
