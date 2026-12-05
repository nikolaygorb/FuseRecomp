#pragma once

#include <bit>
#include <cstdint>
#include <cstring>
#include "../device_layout.h"

namespace fuse::engine::d3d
{
  inline constexpr uint32_t kCursor = kRingCursor, kLimit = 52, kKickThreshold = kRingSafeEnd;
  inline constexpr uint32_t kFlags = kTilingFlags, kQueryTable = 12498, kQueryIndex = 12563;
  inline constexpr uint32_t kIndexBuffer = 12812;

  // SDK virtual heaps exist below 0x80000000 too. The first 64 KiB are
  // reserved; actual object validity is the original draw call's precondition.
  // This guard checks null/reserved addresses and arithmetic overflow only.
  inline bool GuestRange(uint32_t address, uint32_t bytes)
  {
    return address >= 0x10000 && bytes && uint64_t(address) + bytes <= 0x100000000ull;
  }

  template <typename T> T Load(const uint8_t *base, uint32_t address)
  {
    T value;
    std::memcpy(&value, base + address, sizeof(T));
    if constexpr (std::endian::native == std::endian::little)
      value = std::byteswap(value);
    return value;
  }

  template <typename T> void Store(uint8_t *base, uint32_t address, T value)
  {
    if constexpr (std::endian::native == std::endian::little)
      value = std::byteswap(value);
    std::memcpy(base + address, &value, sizeof(T));
  }
} // namespace fuse::engine::d3d
