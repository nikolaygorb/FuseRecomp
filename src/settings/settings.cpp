#include "settings.h"

#include <mutex>

#include <rex/ui/window.h>
#include <rex/ui/windowed_app_context.h>

#include "input/capture.h"

namespace fuse::settings
{
  namespace
  {
    std::mutex window_mutex;
    rex::ui::Window *exit_window = nullptr;
  } // namespace

  void Attach(rex::ui::Window *window)
  {
    input::Attach(window);
    std::lock_guard lock(window_mutex);
    exit_window = window;
  }

  void Detach()
  {
    {
      std::lock_guard lock(window_mutex);
      exit_window = nullptr;
    }
    input::Detach();
  }

  bool RequestExit()
  {
    std::lock_guard lock(window_mutex);
    auto *window = exit_window;
    return window && window->app_context().CallInUIThreadDeferred(
                         [window]
                         {
                           {
                             std::lock_guard lock(window_mutex);
                             if (exit_window != window)
                               return;
                           }
                           window->RequestClose();
                         });
  }
} // namespace fuse::settings
