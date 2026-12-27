#pragma once

#include <string>

namespace fuse::settings::compare
{
  enum class UpscalerState
  {
    kStarting,
    kRunning,
    kFailed
  };

  struct UpscalerReport
  {
    UpscalerState state = UpscalerState::kStarting;
    std::string text;
  };

  bool UpscalerSelected();
  UpscalerReport ReadUpscalerReport();
} // namespace fuse::settings::compare
