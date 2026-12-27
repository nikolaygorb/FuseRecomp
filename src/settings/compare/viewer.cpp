#include "viewer.h"

#include <algorithm>
#include <utility>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ui/imgui_drawer.h>

#include "painter.h"
#include "screen.h"

namespace fuse::settings::compare
{
  namespace
  {
    // What was just changed in the menu, else an option that doesn't wait for the upscaler.
    size_t InitialOption(const std::vector<Option> &options)
    {
      auto initial = std::ranges::find_if(options, &Option::drafted);
      if (initial == options.end())
        initial = std::ranges::find(options, false, &Option::temporal);
      return initial == options.end() ? 0 : size_t(initial - options.begin());
    }
  } // namespace

  Viewer::Viewer(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer &textures,
                 std::function<bool()> other_overlay)
      : ImGuiDialog(drawer), textures_(textures), other_overlay_(std::move(other_overlay))
  {
    // The base constructor added the dialog before IsActive was this class's.
    drawer->RequestActivityUpdate();
  }

  Viewer::~Viewer()
  {
    if (Active())
      Finish();
  }

  void Viewer::Begin(std::vector<Option> options)
  {
    options_ = std::move(options);
    current_ = InitialOption(options_);
    selection_.reset();
    controls_.Acquire();
    Render(Phase::kBefore);
    active_.store(true, std::memory_order_release);
    imgui_drawer()->RequestActivityUpdate();
  }

  std::optional<Selection> Viewer::Take() { return std::exchange(selection_, std::nullopt); }

  void Viewer::Finish()
  {
    preview_.Restore();
    before_.reset();
    after_.reset();
    controls_.Release();
    active_.store(false, std::memory_order_release);
  }

  void Viewer::Render(Phase phase)
  {
    preview_.Restore();
    const auto &option = Current();
    if (rex::cvar::GetFlagByName(option.key) != option.Before())
      return Fail("Live settings changed. Reopen Compare graphics.");
    if (phase == Phase::kAfter && !preview_.Apply(option))
      return Fail("Setting unavailable");
    phase_ = phase;
    message_.clear();
    settling_.Start(phase == Phase::kAfter, option.temporal);
  }

  // The picture before stays: another value can still be tried against it.
  void Viewer::Fail(std::string reason)
  {
    preview_.Restore();
    after_.reset();
    phase_ = Phase::kFailed;
    message_ = std::move(reason);
    REXLOG_WARN("Compare graphics: {} ({})", message_, Current().key);
  }

  void Viewer::Advance()
  {
    if (phase_ != Phase::kBefore && phase_ != Phase::kAfter)
      return;
    const auto &option = Current();
    const bool proposed = phase_ == Phase::kAfter;
    if (rex::cvar::GetFlagByName(option.key) != (proposed ? option.After() : option.Before()))
      return Fail("Live setting changed");
    const auto state = settling_.Update();
    message_ = settling_.Message();
    if (state == Settling::State::kFailed)
      return Fail(message_);
    if (state == Settling::State::kWaiting)
      return;
    auto picture = CaptureFrame(textures_);
    if (!picture)
      return Fail("Preview unavailable");
    if (!proposed)
    {
      before_ = std::move(picture);
      return Render(Phase::kAfter);
    }
    after_ = std::move(picture);
    preview_.Restore();
    phase_ = Phase::kReady;
  }

  ActionSet Viewer::Enabled() const
  {
    ActionSet enabled;
    enabled[kBack] = true;
    enabled[kPreviousOption] = enabled[kNextOption] = options_.size() > 1;
    enabled[kPreviousValue] = enabled[kNextValue] = before_ && options_[current_].choices.size() > 2;
    enabled[kUseBefore] = enabled[kKeepAfter] = phase_ == Phase::kReady;
    return enabled;
  }

  void Viewer::ChangeOption(int direction)
  {
    preview_.Restore();
    current_ = (current_ + options_.size() + direction) % options_.size();
    before_.reset();
    after_.reset();
    Render(Phase::kBefore);
  }

  void Viewer::ChangeValue(int direction)
  {
    preview_.Restore();
    auto &option = Current();
    const auto count = option.choices.size();
    do
      option.after = (option.after + count + direction) % count;
    while (option.after == option.before);
    after_.reset();
    Render(Phase::kAfter);
  }

  void Viewer::Perform(Action action)
  {
    switch (action)
    {
    case kUseBefore:
      selection_ = Selection{Current().key, Current().before};
      return Finish();
    case kKeepAfter:
      selection_ = Selection{Current().key, Current().after};
      return Finish();
    case kBack:
      return Finish();
    case kPreviousOption:
      return ChangeOption(-1);
    case kNextOption:
      return ChangeOption(1);
    case kPreviousValue:
      return ChangeValue(-1);
    case kNextValue:
      return ChangeValue(1);
    case kNoAction:
      return;
    }
  }

  // The upscaler's remarks in brackets: FSR 4 fell back to FSR 3, the scale is too large to upscale.
  std::string Viewer::Note() const
  {
    const auto &text = settling_.UpscalerText();
    const bool remark = phase_ == Phase::kReady && options_[current_].temporal && text.contains('(');
    return remark ? text : std::string();
  }

  void Viewer::OnDraw(ImGuiIO & /*io*/)
  {
    if (!Active())
      return;
    const auto *viewport = ImGui::GetMainViewport();
    if (other_overlay_() || viewport->Size.x <= 0 || viewport->Size.y <= 0)
      return Finish();

    // Before anything is drawn: an action may free the pictures the draw list would hold.
    const Screen screen(*viewport);
    Perform(controls_.Read(screen, Enabled()));
    if (!Active())
      return;
    Advance();

    const auto enabled = Enabled();
    const Scene scene{Current(), before_, after_, enabled, message_, Note(), controls_.Split(),
                      phase_ == Phase::kReady, controls_.Dragging(), controls_.Gamepad()};
    Painter(screen, scene).Draw();
  }
} // namespace fuse::settings::compare
