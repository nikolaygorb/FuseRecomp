#include "draw_plan.h"

#include "device_layout.h"

namespace fuse::engine::d3d
{
  bool Verify(const DrawPlan &p, const uint8_t *base, uint32_t &difference)
  {
    difference = 0;
    if (Load<uint32_t>(base, p.device + kCursor) != uint64_t(p.cursor) + p.size * 4)
      return false;
    for (unsigned i = 0; i < p.dirty.size(); ++i)
      if (Load<uint64_t>(base, p.device + i * 8) != 0)
        return false;
    for (size_t i = 0; i < p.size; ++i)
      if (Load<uint32_t>(base, p.cursor + 4 + uint32_t(i * 4)) != p.storage[i])
      {
        difference = uint32_t(i + 1);
        return false;
      }
    return true;
  }

  void Publish(const DrawPlan &p, uint8_t *base, std::span<const uint32_t> words)
  {
    for (size_t i = 0; i < words.size(); ++i)
      Store(base, p.cursor + 4 + uint32_t(i * 4), words[i]);
    for (unsigned i = 0; i < p.dirty.size(); ++i)
      Store<uint64_t>(base, p.device + i * 8, 0);
    Store<uint32_t>(base, p.device + kCursor, p.cursor + uint32_t(words.size() * 4));
  }
} // namespace fuse::engine::d3d
