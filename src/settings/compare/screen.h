#pragma once

#include <imgui.h>

namespace fuse::settings::compare
{
  // The viewer's areas in window pixels: the picture under a bar at the top and one at the bottom.
  struct Screen
  {
    explicit Screen(const ImGuiViewport &viewport);

    float X(float part) const { return origin.x + size.x * part; }
    float PictureX(float part) const { return picture_min.x + (picture_max.x - picture_min.x) * part; }
    ImVec2 End() const { return {origin.x + size.x, origin.y + size.y}; }
    bool OverPicture(ImVec2 point) const;

    ImVec2 origin, size;
    float scale;
    float top, bottom; // where the bars end and start
    ImVec2 picture_min, picture_max;
  };
} // namespace fuse::settings::compare
