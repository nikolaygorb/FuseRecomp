#include "occlusion_kernel.h"

#include <algorithm>
#include <array>
#include <cstddef>

#include "guest_vector.h"
#include "host_math.h"

namespace fuse::engine::occlusion
{
  namespace
  {
    using Quad = std::array<__m128, 4>;

    constexpr uint32_t kRecordSize = 16;
    // The epilogue's last `li r10,-352` (the stack slot of v79).
    constexpr int64_t kFinalR10 = -352;

    static_assert(offsetof(PPCContext, v63) == offsetof(PPCContext, v0) + 63 * sizeof(PPCVRegister));

    // The caller's constants at r7; its first 64 bytes take the results.
    struct Block
    {
      Quad c56, c60, c64, c52, c48, k;
      __m128 c74, start;
    };

    struct Record
    {
      uint32_t index_offset; // into the four u16 index tables at r5
      uint32_t base_offset;  // into the base address table at r6
      __m128 weights;
    };

    struct Geometry
    {
      Quad d, e, f, s, t;
    };

    struct Shading
    {
      Quad m, x, r, q, y, a;
    };

    struct Input
    {
      uint8_t *base;
      uint32_t index_tables;
      uint32_t base_table;

      Record Fetch(uint32_t address) const
      {
        return {LoadScalar<uint32_t>(base, address), LoadScalar<uint32_t>(base, address + 4),
                LoadVector(base, address)};
      }

      Quad Data(const Record &record) const
      {
        const uint32_t origin = LoadScalar<uint32_t>(base, base_table + record.base_offset);
        Quad data;
        for (uint32_t j = 0; j < 4; ++j)
        {
          const uint32_t index = index_tables + 8 * j + record.index_offset;
          data[j] = LoadVector(base, origin + LoadScalar<uint16_t>(base, index));
        }
        return data;
      }
    };

    Block LoadBlock(uint8_t *base, uint32_t address)
    {
      const auto quad = [&](uint32_t offset)
      {
        Quad values;
        for (uint32_t j = 0; j < 4; ++j)
          values[j] = LoadVector(base, address + offset + 16 * j);
        return values;
      };

      Block block{quad(0), quad(64), quad(128), quad(192), quad(256), {},
                  LoadVector(base, address + 320), LoadVector(base, address + 336)};
      const __m128 scale = LoadVector(base, address + 352);
      for (size_t j = 0; j < 4; ++j)
      {
        const __m128 scaled = _mm_mul_ps(block.c48[j], scale);
        block.k[j] = _mm_mul_ps(scaled, scaled);
      }
      return block;
    }

    // t lacks its c60 term: the generated code adds it in the next step.
    template <bool kFused>
    Geometry Measure(const Block &block, const Record &record, const Quad &data, const Quad &origin)
    {
      const __m128 e_weight = Splat<1>(record.weights);
      const __m128 f_weight = Splat<0>(record.weights);
      Geometry g;
      for (size_t j = 0; j < 4; ++j)
      {
        g.d[j] = _mm_sub_ps(origin[j], block.c48[j]);
        g.e[j] = Madd<kFused>(g.d[j], block.c52[j], _mm_mul_ps(data[j], e_weight));
        g.f[j] = Madd<kFused>(g.d[j], block.c74, _mm_mul_ps(data[j], f_weight));
        g.s[j] = Madd<kFused>(g.d[j], g.d[j], block.k[j]);
        g.s[j] = Madd<kFused>(g.e[j], g.e[j], g.s[j]);
        g.s[j] = Madd<kFused>(g.f[j], g.f[j], g.s[j]);
        g.t[j] = Madd<kFused>(block.c56[j], g.e[j], _mm_mul_ps(block.c64[j], g.d[j]));
      }
      return g;
    }

    template <bool kFused>
    Shading Accumulate(const Block &block, const Geometry &g, const Quad &a, __m128 zero)
    {
      Shading out;
      for (size_t j = 0; j < 4; ++j)
      {
        out.m[j] = _mm_max_ps(Madd<kFused>(block.c60[j], g.f[j], g.t[j]), zero);
        out.r[j] = ReciprocalSqrt(g.s[j]);
        out.q[j] = Reciprocal(g.s[j]);
        out.x[j] = _mm_mul_ps(out.m[j], out.r[j]);
        out.y[j] = _mm_mul_ps(a[j], out.q[j]);
        out.a[j] = Nmsub<kFused>(out.x[j], out.y[j], a[j]);
      }
      return out;
    }

    Quad LoadQuad(const PPCVRegister *v)
    {
      return {_mm_load_ps(v[0].f32), _mm_load_ps(v[1].f32), _mm_load_ps(v[2].f32), _mm_load_ps(v[3].f32)};
    }

    void StoreQuad(PPCVRegister *v, const Quad &values)
    {
      for (size_t j = 0; j < 4; ++j)
        _mm_store_ps(v[j].f32, values[j]);
    }

    // v0-v63 as the generated code leaves them; v64-v79 it restores from its stack.
    void WriteBack(PPCVRegister *v, const Quad &data, const Geometry &g, const Shading &last, const Block &block)
    {
      StoreQuad(v + 0, data);
      StoreQuad(v + 4, g.e);
      StoreQuad(v + 8, g.f);
      StoreQuad(v + 12, g.d);
      StoreQuad(v + 16, g.s);
      StoreQuad(v + 20, g.t);
      StoreQuad(v + 24, last.m);
      StoreQuad(v + 28, last.x);
      StoreQuad(v + 32, last.r);
      StoreQuad(v + 36, last.q);
      StoreQuad(v + 40, last.y);
      StoreQuad(v + 44, last.a);
      StoreQuad(v + 48, block.c48);
      StoreQuad(v + 52, block.c52);
      StoreQuad(v + 56, block.c56);
      StoreQuad(v + 60, block.c60);
    }

    // do { ... } while (--r4 > 0), compared as s32.
    uint32_t StepCount(const PPCContext &ctx)
    {
      return uint32_t(std::max(int32_t(uint32_t(ctx.r4.u64 - 1)), 0)) + 1;
    }

    template <bool kFused>
    void Run(PPCContext &ctx, uint8_t *base)
    {
      PPCVRegister *v = &ctx.v0;
      const Input input{base, ctx.r5.u32, ctx.r6.u32};
      const Block block = LoadBlock(base, ctx.r7.u32);
      // The software pipeline measures the first record from the caller's v0-v3.
      const Quad caller = LoadQuad(v);
      const __m128 zero = _mm_sub_ps(caller[0], caller[0]);

      uint32_t address = ctx.r3.u32;
      Record record = input.Fetch(address);
      Quad data = input.Data(record);
      Geometry geometry = Measure<kFused>(block, record, data, caller);
      Quad a{block.start, block.start, block.start, block.start};

      const auto step = [&]
      {
        address += kRecordSize;
        record = input.Fetch(address);
        data = input.Data(record);
        const Shading shading = Accumulate<kFused>(block, geometry, a, zero);
        geometry = Measure<kFused>(block, record, data, data);
        a = shading.a;
        return shading;
      };

      const uint32_t steps = StepCount(ctx);
      for (uint32_t i = 1; i < steps; ++i)
        step();
      const Shading last = step();
      const uint32_t ahead_index_offset = LoadScalar<uint32_t>(base, address + kRecordSize);

      for (uint32_t j = 0; j < 4; ++j)
        StoreVector(base, ctx.r7.u32 + 16 * j, a[j]);
      WriteBack(v, data, geometry, last, block);
      ctx.r3.s64 += int64_t(kRecordSize) * (steps + 2);
      ctx.r4.s64 -= steps;
      ctx.r8.u64 = ahead_index_offset;
      ctx.r10.s64 = kFinalR10;
    }
  } // namespace

  void RunKernel(PPCContext &ctx, uint8_t *base)
  {
    ctx.fpscr.enableFlushMode();
    if (HostHasFma())
      Run<true>(ctx, base);
    else
      Run<false>(ctx, base);
  }
} // namespace fuse::engine::occlusion
