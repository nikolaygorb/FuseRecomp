#pragma once

#include <cstdint>

#include <rex/ppc/context.h>

namespace fuse::engine::occlusion
{
  // The generated kernel's bits under fuse_vec_estimate_host, with the guest
  // registers in host registers instead of the context.
  void RunKernel(PPCContext &ctx, uint8_t *base);
} // namespace fuse::engine::occlusion
