#pragma once

#include <cstdint>

#include <rex/ppc/context.h>
#include <rex/ppc/func.h>

namespace fuse::engine::occlusion
{
  // Runs both on the same input and logs where they differ; the generated kernel's results stay.
  void VerifyKernel(PPCContext &ctx, uint8_t *base, PPCFunc *generated);
} // namespace fuse::engine::occlusion
