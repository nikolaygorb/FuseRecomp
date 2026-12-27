#pragma once

#include <string>
#include <vector>

#include "../model.h"

namespace fuse::settings::compare
{
  struct Option
  {
    std::string key, label;
    std::vector<Choice> choices; // values as the cvar takes them
    size_t before = 0, after = 0;
    bool drafted = false;  // `after` is the menu's unsaved value
    bool temporal = false; // drawn by the temporal upscaler

    const std::string &Before() const { return choices[before].value; }
    const std::string &After() const { return choices[after].value; }
  };

  std::vector<Option> Options(const Session &session);
} // namespace fuse::settings::compare
