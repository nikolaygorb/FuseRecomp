#pragma once

#include <memory>

#include <rex/ui/immediate_drawer.h>

namespace fuse::settings::compare
{
  using Picture = std::unique_ptr<rex::ui::ImmediateTexture>;

  // The game's last frame; null when it can't be read.
  Picture CaptureFrame(rex::ui::ImmediateDrawer &drawer);
} // namespace fuse::settings::compare
