#pragma once

#include <string>
#include <string_view>

namespace rex::ui
{
  class Window;
}

namespace fuse::mouse
{
  // Once the main window exists / before it goes.
  void AttachMenuPointer(rex::ui::Window *window);
  void DetachMenuPointer();

  // The events since the last poll, "action,x,y;" each (x, y -1 outside the picture); "!"
  // while the menus don't get the mouse (gameplay, an overlay, fuse_mouse_menu_pointer off).
  // A new screen key drops what was queued for the previous screen.
  std::string PollMenuPointer(std::string_view screen);
  // No menu polls any more: the mouse goes back to mouse look / mnk.
  void ReleaseMenuPointer();
} // namespace fuse::mouse
