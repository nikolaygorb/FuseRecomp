#pragma once

#include <immintrin.h>

#include <rex/ppc/intrinsics.h>

namespace fuse::engine::occlusion
{
  inline bool HostHasFma()
  {
#if defined(__FMA__)
    return true;
#else
    return rex::ppc::vec_host_has_fma;
#endif
  }

  // Two roundings, as rex::ppc::vec_fma without FMA: the barrier keeps the compiler from fusing.
  inline __m128 Product(__m128 a, __m128 c)
  {
    __m128 product = _mm_mul_ps(a, c);
    __asm__("" : "+x"(product));
    return product;
  }

  // vmaddfp: a * c + b
  template <bool kFused>
  __m128 Madd(__m128 a, __m128 c, __m128 b)
  {
    if constexpr (kFused)
    {
      __asm__("vfmadd213ps %2, %1, %0" : "+x"(a) : "x"(c), "x"(b));
      return a;
    }
    else
    {
      return _mm_add_ps(Product(a, c), b);
    }
  }

  // vnmsubfp: -(a * c - b)
  template <bool kFused>
  __m128 Nmsub(__m128 a, __m128 c, __m128 b)
  {
    __m128 difference;
    if constexpr (kFused)
    {
      __asm__("vfmsub213ps %2, %1, %0" : "+x"(a) : "x"(c), "x"(b));
      difference = a;
    }
    else
    {
      difference = _mm_sub_ps(Product(a, c), b);
    }
    return _mm_xor_ps(difference, _mm_set1_ps(-0.0f));
  }

  // vrefp
  inline __m128 Reciprocal(__m128 x) { return _mm_div_ps(_mm_set1_ps(1.0f), x); }

  // vrsqrtefp
  inline __m128 ReciprocalSqrt(__m128 x) { return Reciprocal(_mm_sqrt_ps(x)); }

  // vpermwi128 with every lane from host lane kLane
  template <int kLane>
  __m128 Splat(__m128 x)
  {
    return _mm_castsi128_ps(_mm_shuffle_epi32(_mm_castps_si128(x), kLane * 0x55));
  }
} // namespace fuse::engine::occlusion
