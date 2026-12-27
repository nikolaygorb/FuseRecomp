#pragma once

#include <chrono>
#include <cstdint>
#include <string>

#include "upscaler.h"

namespace fuse::settings::compare
{
  // Waits until the frames shown are drawn with the current value alone.
  class Settling
  {
  public:
    enum class State
    {
      kWaiting,
      kSettled,
      kFailed
    };

    // Render thread, once per game frame (not per UI repaint or generated frame).
    static void CountFrame();

    void Start(bool proposed, bool temporal);
    State Update();
    const std::string &Message() const { return message_; } // progress, or why it failed
    const std::string &UpscalerText() const { return upscaler_.text; }

  private:
    using Clock = std::chrono::steady_clock;

    State Fail(std::string reason);

    bool proposed_ = false, temporal_ = false;
    uint64_t start_frame_ = 0, last_frame_ = 0;
    Clock::time_point start_{}, last_progress_{}, next_report_{};
    UpscalerReport upscaler_;
    std::string message_;
  };
} // namespace fuse::settings::compare
