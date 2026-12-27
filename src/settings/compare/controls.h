#pragma once

#include <cstdint>

#include "buttons.h"

namespace rex::input
{
  class InputSystem;
}

namespace fuse::settings::compare
{
  // The viewer's mouse, keyboard and gamepad; the game gets no input meanwhile.
  class Controls
  {
  public:
    ~Controls() { Release(); }

    void Acquire();
    void Release();
    Action Read(const Screen &screen, const ActionSet &enabled);

    float Split() const { return split_; } // the divider's place in the picture, 0..1
    bool Dragging() const { return dragging_; }
    bool Gamepad() const { return gamepad_; } // used last

  private:
    uint16_t PadButtons() const;
    void MoveDivider(const Screen &screen, uint16_t pad);

    rex::input::InputSystem *input_ = nullptr;
    float split_ = 0.5f;
    bool dragging_ = false, gamepad_ = false, first_read_ = true;
    uint16_t held_ = 0, ignored_ = 0;
  };
} // namespace fuse::settings::compare
