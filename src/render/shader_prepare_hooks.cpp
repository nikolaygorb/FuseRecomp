#include "generated/default/fuserecomp_pch.h"

#include <rex/graphics/title_shader.h>

REX_TITLE_SHADER_HOOKS(sub_82AB8E30, sub_82AB8610)

REX_EXTERN(__imp__sub_82A50CE8);

// The level streamer's update(streamer), each frame. The loading screen stays until the shaders of
// the level are compiled: its first load waits in the state before the level starts, as it does
// there for its own data.
REX_HOOK_RAW(sub_82A50CE8) {
  constexpr uint32_t kState = 1804, kFirstLoad = 2347;
  constexpr uint32_t kLoaded = 5;
  const uint32_t streamer = ctx.r3.u32;
  if (REX_LOAD_U32(streamer + kState) == kLoaded && REX_LOAD_U8(streamer + kFirstLoad) &&
      rex::graphics::title::HoldLoadingForShaders()) {
    return;
  }
  __imp__sub_82A50CE8(ctx, base);
}
