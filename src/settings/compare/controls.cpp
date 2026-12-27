#include "controls.h"

#include <algorithm>
#include <utility>

#include <rex/input/input_system.h>
#include <rex/ui/window.h>

#include "../input/system.h"

namespace fuse::settings::compare
{
  namespace
  {
    constexpr float kDividerSpeed = 0.65f, kLongestFrame = 0.05f;

    bool KeyPressed(const Button &button) { return ImGui::IsKeyPressed(button.key, false); }
  } // namespace

  void Controls::Acquire()
  {
    Release();
    split_ = 0.5f;
    dragging_ = gamepad_ = false;
    first_read_ = true;
    held_ = ignored_ = 0;
    input_ = input::System();
    if (input_)
      input_->AddUIInputBlocker();
  }

  void Controls::Release()
  {
    if (auto *input = std::exchange(input_, nullptr))
      input->RemoveUIInputBlocker();
  }

  uint16_t Controls::PadButtons() const
  {
    rex::input::X_INPUT_STATE state{};
    if (!input_ || !input_->window() || !input_->window()->HasFocus() || input_->GetStateForUI(0, &state))
      return 0;
    return state.gamepad.buttons;
  }

  void Controls::MoveDivider(const Screen &screen, uint16_t pad)
  {
    const auto &io = ImGui::GetIO();
    const bool over = screen.OverPicture(io.MousePos);
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
      dragging_ = over;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
      dragging_ = false;
    if (dragging_)
      split_ = (io.MousePos.x - screen.PictureX(0)) / (screen.PictureX(1) - screen.PictureX(0));
    if (over || dragging_)
      ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    const bool right = ImGui::IsKeyDown(ImGuiKey_RightArrow) || (pad & rex::input::X_INPUT_GAMEPAD_DPAD_RIGHT);
    const bool left = ImGui::IsKeyDown(ImGuiKey_LeftArrow) || (pad & rex::input::X_INPUT_GAMEPAD_DPAD_LEFT);
    const float step = float(int(right) - int(left)) * std::min(io.DeltaTime, kLongestFrame) * kDividerSpeed;
    split_ = std::clamp(split_ + step, 0.f, 1.f);
  }

  Action Controls::Read(const Screen &screen, const ActionSet &enabled)
  {
    uint16_t pad = PadButtons();
    // The press that opened the viewer is not one of its own.
    if (std::exchange(first_read_, false))
    {
      ignored_ = pad;
      return kNoAction;
    }
    ignored_ &= pad;
    pad &= ~ignored_;

    // The pad state includes the keyboard's bindings (R may be LB as well): a key counts once.
    const bool click = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool direct = click || std::ranges::any_of(kButtons, KeyPressed);
    const uint16_t pressed = direct ? 0 : pad & ~held_;
    held_ = pad;
    const auto &io = ImGui::GetIO();
    if (pressed)
      gamepad_ = true;
    if (direct || io.MouseDelta.x || io.MouseDelta.y)
      gamepad_ = false;

    MoveDivider(screen, pad);
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
      return kBack;
    for (size_t action = 0; action < kButtons.size(); ++action)
    {
      const auto &button = kButtons[action];
      if (enabled[action] &&
          (KeyPressed(button) || (pressed & button.pad) || (click && Hovered(screen, button))))
        return Action(action);
    }
    return kNoAction;
  }
} // namespace fuse::settings::compare
