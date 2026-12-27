#include "settling.h"

#include <atomic>
#include <utility>

#include <fmt/format.h>
#include <rex/ui/shader_compile_activity.h>

namespace fuse::settings::compare
{
  namespace
  {
    using namespace std::chrono_literals;

    // The longest jitter sequence of FSR, XeSS and DLSS (3x): no older history is left after it.
    constexpr uint64_t kHistoryFrames = 72;
    constexpr uint64_t kPlainFrames = 8;
    constexpr auto kStartLimit = 60s, kFrameLimit = 10s;
    constexpr auto kReportInterval = 100ms;
    // The shader indicator stays silent this long after work begins.
    constexpr auto kShadersKnown = rex::ui::ShaderCompileFilter::kShowAfter + 250ms;

    std::atomic<uint64_t> frames{0};
  } // namespace

  void Settling::CountFrame() { frames.fetch_add(1, std::memory_order_relaxed); }

  void Settling::Start(bool proposed, bool temporal)
  {
    proposed_ = proposed;
    temporal_ = temporal;
    start_frame_ = last_frame_ = frames.load(std::memory_order_relaxed);
    start_ = last_progress_ = Clock::now();
    next_report_ = {};
    upscaler_ = {};
    message_.clear();
  }

  Settling::State Settling::Fail(std::string reason)
  {
    message_ = std::move(reason);
    return State::kFailed;
  }

  Settling::State Settling::Update()
  {
    const auto now = Clock::now();
    const auto frame = frames.load(std::memory_order_relaxed);
    const bool history = UpscalerSelected();
    if (history && now >= next_report_)
    {
      next_report_ = now + kReportInterval;
      upscaler_ = ReadUpscalerReport();
    }

    const bool starting = history && upscaler_.state == UpscalerState::kStarting;
    if (starting || rex::ui::IsShaderCompileIndicatorShown())
    {
      const auto waited = now - start_;
      start_frame_ = last_frame_ = frame;
      last_progress_ = now;
      if (waited > kStartLimit)
        return Fail(starting ? "The upscaler didn't start" : "Shaders are still compiling. Try again later.");
      message_ = fmt::format("{}... {} s", starting ? "Starting the upscaler" : "Compiling shaders",
                             std::chrono::duration_cast<std::chrono::seconds>(waited).count());
      return State::kWaiting;
    }
    // The picture after would not be what its label says; the one before still is the game's.
    if (history && temporal_ && proposed_ && upscaler_.state == UpscalerState::kFailed)
      return Fail(upscaler_.text);

    message_ = proposed_ ? "Rendering after..." : "Rendering before...";
    if (frame != last_frame_)
    {
      last_frame_ = frame;
      last_progress_ = now;
    }
    const bool drawn = frame - start_frame_ >= (history ? kHistoryFrames : kPlainFrames);
    if (drawn && (!proposed_ || now - start_ >= kShadersKnown))
      return State::kSettled;
    return now - last_progress_ > kFrameLimit ? Fail("No new game frames") : State::kWaiting;
  }
} // namespace fuse::settings::compare
