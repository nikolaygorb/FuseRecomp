#include "commands.h"

#include <charconv>
#include <mutex>
#include <optional>

#include "../compare/comparison.h"
#include "../input/capture.h"
#include "../model.h"
#include "../settings.h"
#include "aspect/aspect_ratio.h"
#include "mouse/menu_pointer.h"

namespace fuse::settings::scaleform
{
  namespace
  {
    std::mutex mutex;
    Session session;
    // Why the PC screen can't open (a failed "available"), until it can.
    std::string notice;
    std::optional<size_t> binding;
    bool append_binding = false;

    std::optional<size_t> Index(const std::string &text)
    {
      size_t index = 0;
      const auto end = text.data() + text.size();
      const auto parsed = std::from_chars(text.data(), end, index);
      return !text.empty() && parsed.ec == std::errc{} && parsed.ptr == end ? std::optional(index)
                                                                           : std::nullopt;
    }

    std::optional<double> Number(const std::string &text)
    {
      double number = 0;
      const auto end = text.data() + text.size();
      const auto parsed = std::from_chars(text.data(), end, number);
      return !text.empty() && parsed.ec == std::errc{} && parsed.ptr == end ? std::optional(number)
                                                                           : std::nullopt;
    }

    Reply Binding(const std::string &command, std::span<const std::string> args)
    {
      if (command == "binding_cancel")
      {
        input::Cancel();
        binding.reset();
        return true;
      }
      if (command == "binding_poll")
      {
        auto result = input::Take();
        if (!result || !binding)
          return false;
        if (result->key)
          session.SetBinding(*binding, *result->key, append_binding);
        binding.reset();
        return true;
      }
      const auto index = args.size() >= 2 ? Index(args[1]) : std::nullopt;
      if (!index || !session.CanBind(*index))
        return false;
      if (command == "binding_clear")
        return session.SetBinding(*index, "", false);
      if (command != "binding_begin" || args.size() != 3 || !input::Begin())
        return false;
      binding = index;
      append_binding = args[2] == "add";
      return true;
    }

    // page <page> <row> ...: the row's index.
    std::optional<size_t> RowIndex(std::span<const std::string> args, size_t count)
    {
      return args.size() == count ? Index(args[2]) : std::nullopt;
    }
  } // namespace

  Reply Run(std::span<const std::string> args)
  {
    if (args.empty())
      return {};
    const auto &command = args[0];
    if (command == "pointer")
      return mouse::PollMenuPointer(args.size() >= 2 ? args[1] : std::string());
    if (command == "pointer_release")
    {
      mouse::ReleaseMenuPointer();
      return {};
    }
    if (command == "exit")
      return RequestExit();
    // The HUD movie's full-screen layers (as2/hud_wide.as): reply the 2D's width scale.
    if (command == "hud_wide")
      return std::to_string(aspect::ReportWideLayers(args.size() >= 2 && args[1] == "1"));

    std::lock_guard lock(mutex);
    if (command == "available")
    {
      notice.clear();
      return Available(notice);
    }
    if (command == "status")
      return session.Status().empty() ? notice : session.Status();
    if (command == "open")
    {
      binding.reset();
      return session.Open(args.size() >= 2 && args[1] == "paused");
    }
    if (command == "dirty")
      return session.Dirty();
    if (command == "pending_restart")
      return session.PendingRestart();
    if (command == "apply")
      return session.Apply();
    if (command == "discard")
    {
      session.Discard();
      return true;
    }
    // Reply: why not, empty once it is open.
    if (command == "compare")
      return std::string(compare::Open(session) ? "" : "Nothing to compare with these settings.");
    if (command == "compare_poll")
    {
      if (compare::Active())
        return false;
      if (const auto selection = compare::Take())
        session.Select(*selection);
      return true;
    }
    if (command.starts_with("binding_"))
      return Binding(command, args);
    if (args.size() < 2)
      return {};
    const auto &page = args[1];
    if (command == "page")
      return session.Page(page);
    if (command == "help")
    {
      const auto row = RowIndex(args, 3);
      return row ? session.Help(page, *row) : std::string();
    }
    if (command == "move")
    {
      const auto row = RowIndex(args, 4);
      return row && session.Move(page, *row, args[3] == "-1" ? -1 : 1);
    }
    if (command == "set")
    {
      const auto row = RowIndex(args, 4);
      const auto fraction = args.size() == 4 ? Number(args[3]) : std::nullopt;
      return row && fraction && session.SetFraction(page, *row, *fraction);
    }
    return {};
  }
} // namespace fuse::settings::scaleform
