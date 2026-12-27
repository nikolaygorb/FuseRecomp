#pragma once

#include <array>
#include <bitset>
#include <cstdint>

#include <imgui.h>
#include <rex/input/input.h>

#include "screen.h"

namespace fuse::settings::compare
{
  enum Action
  {
    kBack,
    kPreviousOption,
    kNextOption,
    kPreviousValue,
    kNextValue,
    kUseBefore,
    kKeepAfter,
    kActionCount,
    kNoAction = kActionCount
  };
  using ActionSet = std::bitset<kActionCount>;

  struct Button
  {
    float left, right; // parts of the bar's width
    const char *label;
    ImGuiKey key;
    uint16_t pad;
  };

  inline constexpr std::array<Button, kActionCount> kButtons{{
      {.86f, 1, "Back", ImGuiKey_Escape, rex::input::X_INPUT_GAMEPAD_B},
      {0, .05f, "<", ImGuiKey_UpArrow, rex::input::X_INPUT_GAMEPAD_DPAD_UP},
      {.25f, .30f, ">", ImGuiKey_DownArrow, rex::input::X_INPUT_GAMEPAD_DPAD_DOWN},
      {.30f, .35f, "<", ImGuiKey_Q, rex::input::X_INPUT_GAMEPAD_LEFT_SHOULDER},
      {.50f, .55f, ">", ImGuiKey_E, rex::input::X_INPUT_GAMEPAD_RIGHT_SHOULDER},
      {.55f, .71f, "Use before", ImGuiKey_R, rex::input::X_INPUT_GAMEPAD_X},
      {.71f, .86f, "Keep after", ImGuiKey_Enter, rex::input::X_INPUT_GAMEPAD_A},
  }};
  inline constexpr float kButtonHeight = 40;

  inline bool Hovered(const Screen &screen, const Button &button)
  {
    const auto mouse = ImGui::GetIO().MousePos;
    return mouse.x >= screen.X(button.left) && mouse.x < screen.X(button.right) &&
           mouse.y >= screen.bottom && mouse.y < screen.bottom + kButtonHeight * screen.scale;
  }
} // namespace fuse::settings::compare
