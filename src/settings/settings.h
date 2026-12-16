#pragma once

namespace rex::ui
{
  class Window;
}

namespace fuse::settings
{
  // Once the main window exists / before it goes.
  void Attach(rex::ui::Window *window);
  void Detach();

  // EXIT GAME: closes the window on its UI thread, like closing it by hand.
  bool RequestExit();
} // namespace fuse::settings
