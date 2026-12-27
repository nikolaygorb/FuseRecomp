#pragma once

#include <functional>
#include <optional>

#include "../model.h"

namespace rex::ui
{
  class ImGuiDrawer;
  class ImmediateDrawer;
}

namespace fuse::settings::compare
{
  // Once the overlay's drawers exist / before they go. other_overlay: another one took over.
  void Attach(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer *textures,
              std::function<bool()> other_overlay);
  void Detach();

  // Any thread.
  bool Active();
  // Render thread, once per game frame.
  void OnFrame();

  // The game's UI thread. Open: false when there is nothing to compare.
  bool Open(const Session &session);
  std::optional<Selection> Take();
} // namespace fuse::settings::compare
