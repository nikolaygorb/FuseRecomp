// menu_pointer.cpp - see menu_pointer.h.
#include "menu_pointer.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <iterator>
#include <mutex>
#include <utility>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/ui/display_aspect.h>
#include <rex/ui/virtual_key.h>
#include <rex/ui/window.h>
#include <rex/ui/window_listener.h>

#include "mouse_look.h"
#include "settings/compare/comparison.h"

REXCVAR_DEFINE_BOOL(fuse_mouse_menu_pointer, true, "Mouse",
                    "Mouse in menus: point at an entry and left-click to select it, right-click goes "
                    "back, the wheel moves up / down (Shift: left / right), side buttons are LB / RB")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

namespace fuse::mouse
{
  namespace
  {
    using Button = rex::ui::MouseEvent::Button;
    using Clock = std::chrono::steady_clock;
    constexpr auto kEventLifetime = std::chrono::milliseconds(300);
    constexpr size_t kQueueLimit = 32;
    // Above mnk (0) and mouse look (0): mnk's fire / aim binds don't see clicks in menus.
    // Below the key capture of the bindings (1024).
    constexpr int kListenerPriority = 512;

    // The menu movies' stage, shown in the game's 16:9 picture.
    constexpr double kStageWidth = 1280, kStageHeight = 720;

    struct Event
    {
      char action;
      int x, y;
      Clock::time_point time;
    };

    class Pointer final : public rex::ui::WindowInputListener, public rex::ui::WindowListener
    {
    public:
      std::mutex mutex;
      rex::ui::Window *window = nullptr;
      std::string screen;
      std::deque<Event> events;
      Clock::time_point last_poll{};

      void Reset()
      {
        screen.clear();
        events.clear();
        MouseLook::Get().ReleaseMenuPointer();
      }

      void OnKeyDown(rex::ui::KeyEvent &event) override { Modifier(event, true); }
      void OnKeyUp(rex::ui::KeyEvent &event) override { Modifier(event, false); }

      void OnMouseMove(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (Active())
          Push('m', event);
      }

      void OnMouseDown(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!Active())
          return;
        switch (event.button())
        {
        case Button::kLeft:
          left = true;
          Push('d', event);
          break;
        case Button::kRight:
          right = true;
          break;
        case Button::kMiddle:
          Push('s', event);
          break;
        case Button::kX1:
          Push('[', event);
          break;
        case Button::kX2:
          Push(']', event);
          break;
        default:
          return;
        }
        event.set_handled(true);
      }

      void OnMouseUp(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        const auto button = event.button();
        if ((button == Button::kLeft && std::exchange(left, false)) ||
            (button == Button::kRight && std::exchange(right, false)))
        {
          if (Active())
            Push(button == Button::kLeft ? 'u' : 'b', event);
          event.set_handled(true);
        }
        else if (button == Button::kMiddle || button == Button::kX1 || button == Button::kX2)
        {
          if (Active())
            event.set_handled(true);
        }
      }

      void OnMouseWheel(rex::ui::MouseEvent &event) override
      {
        std::lock_guard lock(mutex);
        if (!Active() || !event.scroll_y())
          return;
        const int steps =
            std::clamp(event.scroll_y() / int(rex::ui::MouseEvent::kScrollPerDetent), -8, 8);
        const bool up = event.scroll_y() > 0;
        for (int step = 0; step < std::max(1, std::abs(steps)); ++step)
          Push(shift ? (up ? '<' : '>') : (up ? '+' : '-'), event);
        event.set_handled(true);
      }

      void OnLostFocus(rex::ui::UISetupEvent &) override
      {
        std::lock_guard lock(mutex);
        Reset();
        left = right = shift = false;
      }

      void OnDestroying(rex::ui::UIEvent &) override
      {
        std::lock_guard lock(mutex);
        Reset();
        window = nullptr;
        left = right = shift = false;
      }

    private:
      bool left = false, right = false, shift = false;

      bool Active() const
      {
        return window && window->HasFocus() && !screen.empty() &&
               Clock::now() - last_poll < kEventLifetime && REXCVAR_GET(fuse_mouse_menu_pointer) &&
               !MouseLook::Get().OverlayWantsMouse() && !settings::compare::Active();
      }

      void Modifier(const rex::ui::KeyEvent &event, bool down)
      {
        using Key = rex::ui::VirtualKey;
        const auto key = event.virtual_key();
        if (key == Key::kShift || key == Key::kLShift || key == Key::kRShift)
        {
          std::lock_guard lock(mutex);
          shift = down;
        }
      }

      void Push(char action, const rex::ui::MouseEvent &event)
      {
        const double width = window->GetActualPhysicalWidth();
        const double height = window->GetActualPhysicalHeight();
        if (width <= 0 || height <= 0)
          return;
        // The picture fills the window, or keeps its shape with bars (present_letterbox): 16:9,
        // or the wider shape the camera draws for (display_aspect), whose centred 16:9 part
        // holds the menus (src/aspect).
        const auto frame = rex::ui::display_aspect::GetTitleFrameAspect();
        const double shape = frame.valid() ? frame.value() : kStageWidth / kStageHeight;
        const bool letterbox = rex::cvar::GetFlagByName("present_letterbox") == "true";
        const double image_height = letterbox ? std::min(height, width / shape) : height;
        const double image_width = letterbox ? image_height * shape : width;
        const double stage_width = image_width * std::min(1.0, kStageWidth / kStageHeight / shape);
        const double x = (event.x() - (width - stage_width) / 2) * kStageWidth / stage_width;
        const double y = (event.y() - (height - image_height) / 2) * kStageHeight / image_height;
        const bool inside = x >= 0 && y >= 0 && x < kStageWidth && y < kStageHeight;
        const Event sample{action, inside ? int(x) : -1, inside ? int(y) : -1, Clock::now()};
        if (action == 'm' && !events.empty() && events.back().action == 'm')
          events.back() = sample;
        else if (events.size() < kQueueLimit)
          events.push_back(sample);
      }
    } pointer;
  } // namespace

  void AttachMenuPointer(rex::ui::Window *window)
  {
    if (!window)
      return;
    {
      std::lock_guard lock(pointer.mutex);
      pointer.window = window;
    }
    window->AddInputListener(&pointer, kListenerPriority);
    window->AddListener(&pointer);
  }

  void DetachMenuPointer()
  {
    rex::ui::Window *window;
    {
      std::lock_guard lock(pointer.mutex);
      pointer.Reset();
      window = std::exchange(pointer.window, nullptr);
    }
    if (!window)
      return;
    window->RemoveInputListener(&pointer);
    window->RemoveListener(&pointer);
  }

  std::string PollMenuPointer(std::string_view screen)
  {
    std::lock_guard lock(pointer.mutex);
    // The graphics comparison needs the cursor free too, whatever the menu does with it.
    const bool wanted = REXCVAR_GET(fuse_mouse_menu_pointer) || settings::compare::Active();
    if (!pointer.window || screen.empty() || !wanted || !MouseLook::Get().RefreshMenuPointer())
    {
      pointer.Reset();
      return "!";
    }
    if (pointer.screen != screen)
    {
      pointer.screen = screen;
      pointer.events.clear();
    }
    const auto now = Clock::now();
    pointer.last_poll = now;
    std::string result;
    for (const auto &event : pointer.events)
    {
      if (now - event.time < kEventLifetime)
        fmt::format_to(std::back_inserter(result), "{},{},{};", event.action, event.x, event.y);
    }
    pointer.events.clear();
    return result;
  }

  void ReleaseMenuPointer()
  {
    std::lock_guard lock(pointer.mutex);
    pointer.Reset();
  }
} // namespace fuse::mouse
