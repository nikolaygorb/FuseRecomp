#pragma once

struct ImFont;
struct ImFontAtlas;

namespace fuse::settings::compare
{
  // The launcher's display font, while the overlay builds its atlas.
  void AddFonts(ImFontAtlas *atlas);
  ImFont *FontFor(float size);
} // namespace fuse::settings::compare
