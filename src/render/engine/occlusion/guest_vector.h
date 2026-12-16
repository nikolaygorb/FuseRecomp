#pragma once

#include <bit>
#include <cstdint>
#include <cstring>

#include <immintrin.h>

#include <rex/ppc/intrinsics.h>
#include <rex/system/xmemory.h>

namespace fuse::engine::occlusion
{
  inline __m128i ByteSwapMask()
  {
    return _mm_loadu_si128(reinterpret_cast<const __m128i *>(rex::ppc::VectorMaskL));
  }

  inline __m128 LoadVector(uint8_t *base, uint32_t address)
  {
    const auto *source = rex::memory::GuestPtr<const __m128i *>(base, address & ~0xFu);
    return _mm_castsi128_ps(_mm_shuffle_epi8(_mm_load_si128(source), ByteSwapMask()));
  }

  inline void StoreVector(uint8_t *base, uint32_t address, __m128 value)
  {
    auto *target = rex::memory::GuestPtr<__m128i *>(base, address & ~0xFu);
    _mm_store_si128(target, _mm_shuffle_epi8(_mm_castps_si128(value), ByteSwapMask()));
  }

  template <typename T>
  T LoadScalar(uint8_t *base, uint32_t address)
  {
    T value;
    std::memcpy(&value, rex::memory::GuestPtr(base, address), sizeof(value));
    return std::byteswap(value);
  }
} // namespace fuse::engine::occlusion
