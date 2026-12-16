#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/thread.h>

REXCVAR_DEFINE_INT32(fuse_poll_pause_spins, 64, "Performance",
                     "Pause between the game's polls: N CPU pauses and one Sleep(0) instead of ten "
                     "Sleep(0), so waiting threads notice the GPU and each other sooner (64: 45 -> 58 FPS). "
                     "0 = the original pause")
    .range(0, 4096)
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_82925188);
REX_EXTERN(__imp__sub_82AA0050);

REX_HOOK_RAW(sub_82925188)
{
  const int32_t spins = REXCVAR_GET(fuse_poll_pause_spins);
  if (spins == 0)
  {
    __imp__sub_82925188(ctx, base);
    return;
  }

  rex::thread::SpinPause(uint32_t(spins));
  ctx.r3.s64 = 0;
  __imp__sub_82AA0050(ctx, base);
}
