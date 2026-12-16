#pragma once

#include <span>
#include <string>
#include <variant>

namespace fuse::settings::scaleform
{
  using Reply = std::variant<std::monostate, bool, std::string>;

  // args[0] is the command.
  Reply Run(std::span<const std::string> args);
} // namespace fuse::settings::scaleform
