#pragma once

#include <optional>
#include <string>

namespace rex::ui
{
  class Window;
}

namespace fuse::settings::input
{
  struct CaptureResult
  {
    std::optional<std::string> key; // nullopt: cancelled
  };

  void Attach(rex::ui::Window *window);
  void Detach();
  bool Begin();
  void Cancel();
  // The result once the key is released; empty until then.
  std::optional<CaptureResult> Take();
} // namespace fuse::settings::input
