#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace fuse::settings::scaleform
{
  // The lobby and pause movies (uncompressed SWF 8 that define lobby.Options) with a DoAction
  // tag added at the end of their first frame, after the frame's class definitions. Empty for
  // any other movie.
  std::vector<uint8_t> PatchMenuMovie(std::span<const uint8_t> movie);

  // The HUD movie (HUD.swf: the frame function InitHealth) with as2/hud_wide.as added the same
  // way: its full-screen layers on screens wider than 16:9 (src/aspect). Empty for any other.
  std::vector<uint8_t> PatchHudMovie(std::span<const uint8_t> movie);
} // namespace fuse::settings::scaleform
