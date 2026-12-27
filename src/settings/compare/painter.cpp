#include "painter.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

#include <fmt/format.h>

#include "fonts.h"

namespace fuse::settings::compare
{
  namespace
  {
    // launcher.toml's [theme].
    constexpr ImU32 kBackground = IM_COL32(0x08, 0x0B, 0x10, 255), kBar = IM_COL32(0x0E, 0x14, 0x1B, 245);
    constexpr ImU32 kButton = IM_COL32(0x1F, 0x2C, 0x3A, 240), kButtonHot = IM_COL32(0x28, 0x38, 0x49, 255);
    constexpr ImU32 kText = IM_COL32(0xE6, 0xED, 0xF3, 255), kDisabled = IM_COL32(0x98, 0xA8, 0xB8, 130);
    constexpr ImU32 kAccent = IM_COL32(0xF2, 0xA5, 0x16, 255), kAccent2 = IM_COL32(0x3F, 0xB4, 0xE6, 255);

    constexpr float kTextSize = 22;

    ImU32 ButtonColor(Action action)
    {
      switch (action)
      {
      case kUseBefore:
        return kText;
      case kPreviousValue:
      case kNextValue:
      case kKeepAfter:
        return kAccent;
      default:
        return kAccent2;
      }
    }
  } // namespace

  Painter::Painter(const Screen &screen, const Scene &scene)
      : screen_(screen), scene_(scene), list_(ImGui::GetForegroundDrawList())
  {
  }

  void Painter::Draw() const
  {
    DrawPictures();
    DrawHeader();
    DrawButtons();
    DrawHints();
  }

  void Painter::Text(float centre, float y, float room, ImU32 color, const std::string &text) const
  {
    const float full = kTextSize * screen_.scale;
    const float width = std::max(1.f, FontFor(full)->CalcTextSizeA(full, FLT_MAX, 0, text.c_str()).x);
    const float fit = std::min(1.f, room * screen_.size.x / width), size = full * fit;
    list_->AddText(FontFor(size), size, {screen_.X(centre) - width * fit / 2, y - size / 2}, color,
                   text.c_str());
  }

  // Both pictures keep the same bounds: the divider moves only what is clipped.
  void Painter::DrawPicture(const Picture &picture, float left, float right) const
  {
    if (!picture || left >= right)
      return;
    list_->PushClipRect({left, screen_.picture_min.y}, {right, screen_.picture_max.y}, true);
    list_->AddImage(reinterpret_cast<ImTextureID>(picture.get()), screen_.picture_min, screen_.picture_max);
    list_->PopClipRect();
  }

  void Painter::DrawPictures() const
  {
    list_->AddRectFilled(screen_.origin, screen_.End(), kBackground);
    if (!scene_.ready)
    {
      DrawPicture(scene_.before, screen_.PictureX(0), screen_.PictureX(1));
      DrawMessage();
      return;
    }
    const float edge = screen_.PictureX(scene_.split);
    DrawPicture(scene_.before, screen_.PictureX(0), edge);
    DrawPicture(scene_.after, edge, screen_.PictureX(1));
    DrawDivider(edge);
  }

  void Painter::DrawMessage() const
  {
    const float middle = screen_.origin.y + screen_.size.y / 2, half = 24 * screen_.scale;
    list_->AddRectFilled({screen_.X(0), middle - half}, {screen_.X(1), middle + half}, kBar);
    Text(.5f, middle, .95f, kAccent, scene_.message);
  }

  void Painter::DrawDivider(float x) const
  {
    const float scale = screen_.scale, radius = 16 * scale, room = radius + scale;
    list_->AddLine({x, screen_.top}, {x, screen_.bottom}, kAccent2, std::max(1.f, 2 * scale));
    const float left = screen_.PictureX(0) + room, right = std::max(left, screen_.PictureX(1) - room);
    const ImVec2 grip{std::clamp(x, left, right), (screen_.top + screen_.bottom) / 2};
    list_->AddCircleFilled(grip, radius, kBar);
    list_->AddCircle(grip, radius, kAccent2, 32, scale);
    for (const float side : {-scale, scale})
      list_->AddTriangleFilled({grip.x + side * 10, grip.y}, {grip.x + side * 3, grip.y - 5 * scale},
                               {grip.x + side * 3, grip.y + 5 * scale}, kAccent2);
  }

  void Painter::DrawHeader() const
  {
    const auto &option = scene_.option;
    const float y = (screen_.origin.y + screen_.top) / 2;
    list_->AddRectFilled(screen_.origin, {screen_.X(1), screen_.top}, kBar);
    Text(.21f, y, .4f, kText, "Before   " + option.choices[option.before].label);
    Text(.50f, y, .14f, kAccent2, fmt::format("{}%", std::lround(scene_.split * 100)));
    Text(.79f, y, .4f, kAccent,
         "After   " + option.choices[option.after].label + (scene_.note.empty() ? "" : ": " + scene_.note));
  }

  void Painter::DrawButtons() const
  {
    const auto &option = scene_.option;
    const float scale = screen_.scale, y = screen_.bottom + kButtonHeight / 2 * scale;
    const bool many_values = option.choices.size() > 2;
    list_->AddRectFilled({screen_.X(0), screen_.bottom}, screen_.End(), kBar);
    for (size_t index = 0; index < kButtons.size(); ++index)
    {
      const auto action = Action(index);
      if (!many_values && (action == kPreviousValue || action == kNextValue))
        continue;
      const auto &button = kButtons[index];
      const bool enabled = scene_.enabled[index];
      const bool hot = enabled && !scene_.dragging && Hovered(screen_, button);
      list_->AddRectFilled({screen_.X(button.left) + scale, screen_.bottom + scale},
                           {screen_.X(button.right) - scale, screen_.bottom + (kButtonHeight - 1) * scale},
                           hot ? kButtonHot : kButton);
      Text((button.left + button.right) / 2, y, button.right - button.left - .01f,
           enabled ? ButtonColor(action) : kDisabled, button.label);
    }
    Text(.15f, y, .19f, kAccent2, option.label);
    Text(.425f, y, many_values ? .14f : .23f, kAccent, option.choices[option.after].label);
  }

  void Painter::DrawHints() const
  {
    Text(.5f, screen_.bottom + 56 * screen_.scale, .96f, kText,
         scene_.gamepad
             ? "Left/right slide    Up/down setting    LB/RB value    X before    A after    B back"
             : "Drag to slide    Up/down setting    Q/E value    R before    Enter after    Esc back");
  }
} // namespace fuse::settings::compare
