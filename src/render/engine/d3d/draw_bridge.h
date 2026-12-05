#pragma once

#include <cstdint>
#include <rex/ppc/func.h>

namespace rex
{
  class Runtime;
}
namespace fuse::engine::d3d
{
  void Initialize(rex::Runtime &runtime);
  void Shutdown();
  void DrawCall(PPCContext &ctx, uint8_t *base, bool indexed, PPCFunc *original);
  void OnSwap();
} // namespace fuse::engine::d3d
