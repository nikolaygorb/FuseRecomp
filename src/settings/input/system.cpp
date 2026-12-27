#include "system.h"

#include <rex/input/input_system.h>
#include <rex/runtime.h>

namespace fuse::settings::input
{
  rex::input::InputSystem *System()
  {
    auto *runtime = rex::Runtime::instance();
    return runtime ? dynamic_cast<rex::input::InputSystem *>(runtime->input_system()) : nullptr;
  }
} // namespace fuse::settings::input
