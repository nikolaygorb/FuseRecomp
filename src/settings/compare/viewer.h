#pragma once

#include <atomic>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <rex/ui/imgui_dialog.h>

#include "controls.h"
#include "option.h"
#include "picture.h"
#include "preview.h"
#include "settling.h"

namespace fuse::settings::compare
{
  // Begin and Take: the game's UI thread, while inactive. The rest: the window's UI thread, while
  // active. `active_` hands the members over between them.
  class Viewer final : public rex::ui::ImGuiDialog
  {
  public:
    Viewer(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer &textures,
           std::function<bool()> other_overlay);
    ~Viewer() override;

    static bool Active() { return active_.load(std::memory_order_acquire); }

    void Begin(std::vector<Option> options);
    std::optional<Selection> Take();

    bool IsActive() const override { return Active(); }
    bool WantsContinuousRepaint() const override { return Active(); }

  protected:
    void OnDraw(ImGuiIO &io) override;

  private:
    enum class Phase
    {
      kBefore,
      kAfter,
      kReady,
      kFailed
    };

    Option &Current() { return options_[current_]; }
    ActionSet Enabled() const;
    void Render(Phase phase);
    void Fail(std::string reason);
    void Advance();
    void Perform(Action action);
    void ChangeOption(int direction);
    void ChangeValue(int direction);
    void Finish();
    std::string Note() const;

    static inline std::atomic<bool> active_{false};

    rex::ui::ImmediateDrawer &textures_;
    std::function<bool()> other_overlay_;
    std::vector<Option> options_;
    size_t current_ = 0;
    Phase phase_ = Phase::kBefore;
    Picture before_, after_;
    Preview preview_;
    Settling settling_;
    Controls controls_;
    std::string message_;
    std::optional<Selection> selection_;
  };
} // namespace fuse::settings::compare
