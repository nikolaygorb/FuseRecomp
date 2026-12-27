#include "fonts.h"

#include <array>
#include <filesystem>

#include <imgui.h>
#include <rex/filesystem.h>
#include <rex/logging.h>

namespace fuse::settings::compare
{
  namespace
  {
    // The atlas is built once, before the window's size is known, and one size blurs when scaled.
    constexpr std::array kSizes{24.f, 48.f, 96.f};
    std::array<ImFont *, kSizes.size()> fonts{};
  } // namespace

  void AddFonts(ImFontAtlas *atlas)
  {
    const auto file = rex::filesystem::GetExecutableFolder() / "launcher" / "fonts" / "Agdasima-Bold.ttf";
    const auto path = rex::path_to_utf8(file);
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error))
    {
      REXLOG_WARN("Compare graphics: no {}, the overlay's font is used", path);
      return;
    }
    for (size_t index = 0; index < fonts.size(); ++index)
      fonts[index] = atlas->AddFontFromFileTTF(path.c_str(), kSizes[index]);
  }

  ImFont *FontFor(float size)
  {
    for (size_t index = 0; index < fonts.size(); ++index)
    {
      if (fonts[index] && (size <= kSizes[index] || index + 1 == fonts.size()))
        return fonts[index];
    }
    return ImGui::GetFont();
  }
} // namespace fuse::settings::compare
