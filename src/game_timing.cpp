#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/thread.h>

#include "game_cvars.h"

REXCVAR_DEFINE_BOOL(fuse_physics_frame_step, true, "Gameplay",
                    "Physics steps with the frame: each frame's time in equal steps of at most "
                    "1/30 s (one step a frame from 30 FPS up) instead of fixed 1/30 s steps that "
                    "only every other frame gets at 60 FPS. Same as the console at 30 FPS.")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(fuse_realtime_clock, true, "Gameplay",
                    "Game time never runs ahead of real time: frames shorter than the frame lock "
                    "count as long as they took instead of a whole locked frame")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REXCVAR_DEFINE_BOOL(fuse_timing_log, false, "Debug",
                    "Log every 5 s: frames, wall time, the game's real and game time, physics "
                    "steps and physics time (they should all advance at the wall clock's rate)")
    .lifecycle(rex::cvar::Lifecycle::kHotReload);

REX_EXTERN(__imp__sub_828F8600);
REX_EXTERN(__imp__sub_828F9760);
REX_EXTERN(__imp__sub_828F7BD8);
REX_EXTERN(__imp__sub_828B9468);
REX_EXTERN(__imp__sub_828B9380);
REX_EXTERN(__imp__sub_8293FA98);

namespace
{
  int32_t target_fps = 60;
  constexpr float kConsoleStep = 1.0f / 30.0f;
  // A frame up to this long is one physics step: frame times jitter around 1/30 s at 30 FPS.
  constexpr float kMaxStep = kConsoleStep * 1.15f;
  constexpr double kRealtimeMinFrame = 1.0 / 240.0;

  constexpr uint32_t kTimerMinFrame = 64; // double, timer 83444940

  constexpr uint32_t kPhysicsStep = 0x8323C270; // float, read by StartStep and friends
  constexpr uint32_t kGameClock = 0x83444A00;   // advanced by sub_828B9468
  constexpr uint32_t kClockDt = kGameClock + 8; // double
  constexpr uint32_t kClockPaused = kGameClock + 16;
  constexpr uint32_t kPhysics = 0x83467500;
  constexpr uint32_t kPhysicsSteps = kPhysics + 656; // s32: sub_828F7218's estimate (>= 1)

  uint32_t Load32(uint8_t *base, uint32_t address)
  {
    uint32_t value;
    std::memcpy(&value, base + address, sizeof(value));
    return std::byteswap(value);
  }

  void Store32(uint8_t *base, uint32_t address, uint32_t value)
  {
    value = std::byteswap(value);
    std::memcpy(base + address, &value, sizeof(value));
  }

  double LoadDouble(uint8_t *base, uint32_t address)
  {
    uint64_t value;
    std::memcpy(&value, base + address, sizeof(value));
    return std::bit_cast<double>(std::byteswap(value));
  }

  void StoreDouble(uint8_t *base, uint32_t address, double value)
  {
    const uint64_t bits = std::byteswap(std::bit_cast<uint64_t>(value));
    std::memcpy(base + address, &bits, sizeof(bits));
  }

  // The timer's own minimum frame time, from sub_828B9380; 0 = not seen yet.
  std::atomic<double> g_game_min_frame{0.0};

  void PaceFrame()
  {
    using Clock = std::chrono::steady_clock;
    static thread_local Clock::time_point previous{};
    const auto now = Clock::now();
    const auto interval = std::chrono::ceil<Clock::duration>(
        std::chrono::duration<double>{1.0 / target_fps});
    const auto deadline = previous + interval;
    if (deadline > now)
    {
      rex::thread::Sleep(std::chrono::ceil<std::chrono::microseconds>(deadline - now));
      previous = deadline;
    }
    else
    {
      previous = now;
    }
  }

  void StoreFloat(uint8_t *base, uint32_t address, float value)
  {
    Store32(base, address, std::bit_cast<uint32_t>(value));
  }

  float LoadFloat(uint8_t *base, uint32_t address)
  {
    return std::bit_cast<float>(Load32(base, address));
  }

  // The frame's dt in equal steps of at most kMaxStep; 1/30 when the cvar is off or dt is odd.
  float StepFor(float dt)
  {
    if (!REXCVAR_GET(fuse_physics_frame_step) || !std::isfinite(dt) || !(dt > 0.0f) ||
        dt > 0.25f)
      return kConsoleStep;
    const float steps = std::max(1.0f, std::ceil(dt / kMaxStep));
    return dt / steps;
  }

  // fuse_timing_log
  struct TimingLog
  {
    using Clock = std::chrono::steady_clock;
    Clock::time_point start{};
    uint32_t frames = 0;
    double real = 0.0;
    double game = 0.0;
    uint32_t steps = 0;
    double physics = 0.0;
    uint32_t estimated_steps = 0;
    float min_step = 1.0f;
    float max_step = 0.0f;
  };
  TimingLog g_log; // main thread only, except the step counters below
  std::atomic<uint32_t> g_steps{0};
  std::atomic<uint64_t> g_physics_us{0};
  std::atomic<uint32_t> g_min_step_bits{std::bit_cast<uint32_t>(1.0f)};
  std::atomic<uint32_t> g_max_step_bits{0};

  void LogFrame(double game_dt, double real_dt)
  {
    if (!REXCVAR_GET(fuse_timing_log))
    {
      g_log.start = {};
      return;
    }
    const auto now = TimingLog::Clock::now();
    if (g_log.start == TimingLog::Clock::time_point{})
    {
      g_log = {};
      g_log.start = now;
      g_steps.store(0);
      g_physics_us.store(0);
      g_min_step_bits.store(std::bit_cast<uint32_t>(1.0f));
      g_max_step_bits.store(0);
      return;
    }
    ++g_log.frames;
    g_log.real += real_dt;
    g_log.game += game_dt;

    const double wall = std::chrono::duration<double>(now - g_log.start).count();
    if (wall < 5.0)
      return;
    const uint32_t steps = g_steps.exchange(0);
    const double physics = double(g_physics_us.exchange(0)) * 1e-6;
    const float min_step = std::bit_cast<float>(g_min_step_bits.exchange(std::bit_cast<uint32_t>(1.0f)));
    const float max_step = std::bit_cast<float>(g_max_step_bits.exchange(0));
    REXLOG_INFO("Fuse timing: {:.2f} s wall, {} frames ({:.1f} FPS); game real {:.3f}x, "
                "game time {:.3f}x; physics {} steps ({:.1f}/s, {:.4f}-{:.4f} s), "
                "physics time {:.3f}x; estimate {} steps; frame step {}",
                wall, g_log.frames, g_log.frames / wall, g_log.real / wall, g_log.game / wall,
                steps, steps / wall, steps ? min_step : 0.0f, max_step, physics / wall,
                g_log.estimated_steps, REXCVAR_GET(fuse_physics_frame_step) ? "on" : "off");
    g_log = {};
    g_log.start = now;
  }
} // namespace

void fuse::timing::InitializeFrameRate()
{
  target_fps = REXCVAR_GET(fuse_target_fps);
  if (rex::cvar::GetFlagSource("fuse_target_fps") == rex::cvar::Source::kDefault &&
      rex::cvar::GetFlagSource("fuse_fps60") != rex::cvar::Source::kDefault)
  {
    target_fps = REXCVAR_GET(fuse_fps60) ? 60 : 30;
  }
  rex::cvar::SetFlagByName("guest_vblank_rate", std::to_string(target_fps == 30 ? 60 : target_fps));
}

int32_t fuse::timing::TargetFps()
{
  return target_fps;
}

// Timer setup (once, engine init): remember its minimum frame time.
REX_HOOK_RAW(sub_828B9380)
{
  const uint32_t timer = ctx.r3.u32;
  __imp__sub_828B9380(ctx, base);
  g_game_min_frame.store(LoadDouble(base, timer + kTimerMinFrame), std::memory_order_relaxed);
}

// Timer tick (r3 = timer 83444940, from sub_828B9430 in the main loop): the frame's dt is
// max(measured, +64).
REX_HOOK_RAW(sub_8293FA98)
{
  PaceFrame();
  const uint32_t timer = ctx.r3.u32;
  double game_min = g_game_min_frame.load(std::memory_order_relaxed);
  if (!(game_min > 0.0))
  {
    game_min = LoadDouble(base, timer + kTimerMinFrame);
    g_game_min_frame.store(game_min, std::memory_order_relaxed);
  }
  StoreDouble(base, timer + kTimerMinFrame,
              REXCVAR_GET(fuse_realtime_clock) ? std::min(game_min, kRealtimeMinFrame)
                                               : game_min);
  __imp__sub_8293FA98(ctx, base);
}

// UpdateFirst: stores the frame's dt (physics +652), estimates its steps (sub_828F7218) and
// drives the ragdolls (sub_82873000) with them, when the clock is not paused.
REX_HOOK_RAW(sub_828F8600)
{
  if (!base[kClockPaused])
    StoreFloat(base, kPhysicsStep, StepFor(float(LoadDouble(base, kClockDt))));
  __imp__sub_828F8600(ctx, base);
  if (REXCVAR_GET(fuse_timing_log) && !base[kClockPaused])
    g_log.estimated_steps += Load32(base, kPhysicsSteps);
}

// Physics world creation: hkpWorldCinfo gets the console's step.
REX_HOOK_RAW(sub_828F9760)
{
  StoreFloat(base, kPhysicsStep, kConsoleStep);
  __imp__sub_828F9760(ctx, base);
}

// StartStep: one Havok step of the float at 8323C270.
REX_HOOK_RAW(sub_828F7BD8)
{
  if (REXCVAR_GET(fuse_timing_log))
  {
    const float step = LoadFloat(base, kPhysicsStep);
    g_steps.fetch_add(1, std::memory_order_relaxed);
    g_physics_us.fetch_add(uint64_t(double(step) * 1e6 + 0.5), std::memory_order_relaxed);
    const uint32_t bits = std::bit_cast<uint32_t>(step);
    uint32_t seen = g_min_step_bits.load(std::memory_order_relaxed);
    while (step < std::bit_cast<float>(seen) &&
           !g_min_step_bits.compare_exchange_weak(seen, bits, std::memory_order_relaxed))
    {
    }
    seen = g_max_step_bits.load(std::memory_order_relaxed);
    while (step > std::bit_cast<float>(seen) &&
           !g_max_step_bits.compare_exchange_weak(seen, bits, std::memory_order_relaxed))
    {
    }
  }
  __imp__sub_828F7BD8(ctx, base);
}

// Game clock advance, once a frame from the main loop (sub_82909878): f1 = game dt,
// f2 = measured real dt.
REX_HOOK_RAW(sub_828B9468)
{
  const double game_dt = ctx.f1.f64;
  const double real_dt = ctx.f2.f64;
  __imp__sub_828B9468(ctx, base);
  LogFrame(game_dt, real_dt);
}
