#pragma once

#include <string>

#include "buttons.h"
#include "option.h"
#include "picture.h"
#include "screen.h"

namespace fuse::settings::compare
{
  // What the viewer shows in one frame.
  struct Scene
  {
    const Option &option;
    const Picture &before, &after;
    const ActionSet &enabled;
    const std::string &message; // shown until both pictures are ready
    std::string note;           // about the picture after
    float split;
    bool ready, dragging, gamepad;
  };

  class Painter
  {
  public:
    Painter(const Screen &screen, const Scene &scene);
    void Draw() const;

  private:
    void DrawPictures() const;
    void DrawPicture(const Picture &picture, float left, float right) const;
    void DrawDivider(float x) const;
    void DrawMessage() const;
    void DrawHeader() const;
    void DrawButtons() const;
    void DrawHints() const;
    // Centred at (`centre` of the width, y), made smaller when wider than `room` of the width.
    void Text(float centre, float y, float room, ImU32 color, const std::string &text) const;

    const Screen &screen_;
    const Scene &scene_;
    ImDrawList *list_;
  };
} // namespace fuse::settings::compare
