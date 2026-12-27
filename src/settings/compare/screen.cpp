#include "screen.h"

#include <algorithm>

#include <rex/ui/display_aspect.h>
#include <rex/ui/flags.h>

namespace fuse::settings::compare
{
  namespace
  {
    constexpr float kTopBar = 38, kBottomBar = 74;

    // As the presenter fits the game's picture, so opening the viewer moves nothing.
    ImVec2 PictureSize(ImVec2 window)
    {
      if (!REXCVAR_GET(present_letterbox))
        return window;
      const auto ratio = rex::ui::display_aspect::GetTitleFrameAspect();
      const float aspect = ratio.valid() ? float(ratio.value()) : 16.f / 9;
      return {std::min(window.x, window.y * aspect), std::min(window.y, window.x / aspect)};
    }
  } // namespace

  Screen::Screen(const ImGuiViewport &viewport)
      : origin(viewport.Pos), size(viewport.Size), scale(std::min(size.x / 960, size.y / 510)),
        top(origin.y + kTopBar * scale), bottom(origin.y + size.y - kBottomBar * scale)
  {
    const auto picture = PictureSize(size);
    picture_min = {origin.x + (size.x - picture.x) / 2, origin.y + (size.y - picture.y) / 2};
    picture_max = {picture_min.x + picture.x, picture_min.y + picture.y};
  }

  bool Screen::OverPicture(ImVec2 point) const
  {
    return point.x >= picture_min.x && point.x <= picture_max.x && point.y > top && point.y < bottom;
  }
} // namespace fuse::settings::compare
