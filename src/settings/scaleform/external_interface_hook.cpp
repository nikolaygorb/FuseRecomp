#include "generated/default/fuserecomp_pch.h"

#include <algorithm>
#include <bit>
#include <cstring>
#include <mutex>
#include <string>
#include <variant>
#include <vector>

#include <fmt/format.h>
#include <rex/hook.h>
#include <rex/runtime.h>
#include <rex/system/xmemory.h>

#include "commands.h"

REX_EXTERN(__imp__sub_82802788); // global ExternalInterface methods (hash, args, count)
REX_EXTERN(sub_824D4B30);        // GFxValue::~GFxValue

namespace
{
  constexpr uint32_t kMovieView = 0x833CA4A4;  // the game's GFxMovieView
  constexpr uint32_t kSetReturnValue = 200;    // its vtable slot 50
  constexpr uint32_t kMaxArguments = 4;

  // GFxValue: +0 object interface, +4 type, +8 value (16 bytes).
  constexpr uint32_t kValueSize = 16;
  constexpr uint32_t kBoolean = 2, kNumber = 3, kString = 4;
  constexpr uint32_t kTypeFlags = 0x70; // not part of the type
  constexpr uint32_t kManaged = 0x40;   // the value points at a string node (+0: the text)

  constexpr uint32_t Djb2(std::string_view text)
  {
    uint32_t hash = 5381;
    for (const char c : text)
      hash = hash * 33 + uint32_t(int32_t(static_cast<signed char>(c)));
    return hash;
  }
  constexpr uint32_t kMethod = Djb2("FusePcSettings");

  // A reply is copied by SetExternalInterfaceRetVal; one guest buffer serves them all.
  constexpr uint32_t kTextLimit = 16 * 1024;
  std::mutex reply_mutex;
  uint32_t reply_buffer = 0;

  std::string Argument(uint8_t *base, uint32_t value)
  {
    const uint32_t flags = REX_LOAD_U32(value + 4);
    const uint32_t type = flags & 0xFF & ~kTypeFlags;
    if (type == kBoolean)
      return REX_LOAD_U8(value + 8) ? "true" : "false";
    if (type == kNumber)
      return fmt::format("{}", std::bit_cast<double>(REX_LOAD_U64(value + 8)));
    if (type != kString)
      return {};
    uint32_t text = REX_LOAD_U32(value + 8);
    if (text && (flags & kManaged))
      text = REX_LOAD_U32(text);
    if (!text)
      return {};
    const auto *chars = reinterpret_cast<const char *>(REX_RAW_ADDR(text));
    return std::string(chars, strnlen(chars, 1024));
  }

  void CallGuest(PPCContext &ctx, uint8_t *base, uint32_t function)
  {
    REX_CALL_INDIRECT_FUNC(function);
  }

  void Answer(PPCContext &parent, uint8_t *base, const fuse::settings::scaleform::Reply &reply)
  {
    if (std::holds_alternative<std::monostate>(reply))
      return;
    const uint32_t view = REX_LOAD_U32(kMovieView);
    if (!view)
      return;
    std::lock_guard lock(reply_mutex);
    if (!reply_buffer)
    {
      auto *runtime = rex::Runtime::instance();
      auto *memory = runtime ? runtime->memory() : nullptr;
      reply_buffer = memory ? memory->SystemHeapAlloc(kValueSize + kTextLimit) : 0;
      if (!reply_buffer)
        return;
    }
    const uint32_t value = reply_buffer;
    std::memset(REX_RAW_ADDR(value), 0, kValueSize);
    if (const auto *flag = std::get_if<bool>(&reply))
    {
      REX_STORE_U32(value + 4, kBoolean);
      REX_STORE_U8(value + 8, *flag ? 1 : 0);
    }
    else
    {
      const auto &text = std::get<std::string>(reply);
      const auto length = std::min<size_t>(text.size(), kTextLimit - 1);
      std::memcpy(REX_RAW_ADDR(value + kValueSize), text.data(), length);
      REX_STORE_U8(value + kValueSize + uint32_t(length), 0);
      REX_STORE_U32(value + 4, kString);
      REX_STORE_U32(value + 8, value + kValueSize);
    }
    rex::CallFrame frame(parent);
    frame.ctx.r3.u64 = view;
    frame.ctx.r4.u64 = value;
    CallGuest(frame.ctx, base, REX_LOAD_U32(REX_LOAD_U32(view) + kSetReturnValue));
    frame.ctx.r3.u64 = value;
    sub_824D4B30(frame.ctx, base);
  }
} // namespace

REX_HOOK_RAW(sub_82802788)
{
  if (ctx.r3.u32 != kMethod)
  {
    __imp__sub_82802788(ctx, base);
    return;
  }
  const uint32_t values = ctx.r4.u32;
  const uint32_t count = std::min(ctx.r5.u32, kMaxArguments);
  std::vector<std::string> arguments;
  for (uint32_t index = 0; values && index < count; ++index)
    arguments.push_back(Argument(base, values + index * kValueSize));
  Answer(ctx, base, fuse::settings::scaleform::Run(arguments));
}
