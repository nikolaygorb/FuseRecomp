#pragma once

namespace rex::input
{
  class InputSystem;
}

namespace fuse::settings::input
{
  // The SDK's input system; null when there is none.
  rex::input::InputSystem *System();
} // namespace fuse::settings::input
