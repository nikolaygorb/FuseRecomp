#include "model.h"

#include <algorithm>
#include <cmath>

#include <fmt/format.h>
#include <rex/filesystem.h>

#include "launcher/launcher_bindings.h"

namespace fuse::settings
{
  namespace
  {
    // Graphics rows that need no restart of the renderer setup: the upscaling, sharpening,
    // anti-aliasing and filtering. Renderer, API and adapter stay in the launcher.
    constexpr std::string_view kGraphics[] = {
        "native_resolution_scale", "native_temporal_upscaler", "native_scene_upscale",
        "native_fsr_sharpness",    "native_frame_generation",  "present_effect",
        "present_fsr_sharpness_reduction", "present_cas_additional_sharpness",
        "swap_post_effect",        "anisotropic_override"};

    // Languages on the Fuse disc (language_hook.cpp turns the others into English).
    constexpr std::string_view kLanguages[] = {"1", "3", "4", "5"};

    bool Include(const Row &row)
    {
      // Buttons (bindings, logs, reset) and read-only rows are the launcher's.
      if (row.key.empty() || row.disabled || !row.action.empty())
        return false;
      if (row.key == "user_language" || row.page == "Game")
        return true;
      if (row.page == "Display")
        return row.key != "monitor";
      if (row.page == "Controls")
        return row.key != "input_backend";
      return row.page == "Graphics" && std::ranges::find(kGraphics, row.key) != std::end(kGraphics);
    }

    void FillChoices(Row &row, const Capabilities &caps)
    {
      if (row.kind == RowKind::kToggle)
      {
        // Index 1 is always ON, also for rows that are on while their setting is false.
        row.choices = {{row.invert ? "true" : "false", "Off", ""},
                       {row.invert ? "false" : "true", "On", ""}};
      }
      else if (row.kind == RowKind::kSlider && row.step > 0)
      {
        row.choices.clear();
        const long count = std::clamp(std::lround((row.max - row.min) / row.step), 0L, 1000L);
        for (long index = 0; index <= count; ++index)
        {
          const double value = row.min + double(index) * row.step;
          row.choices.push_back(
              {row.integer ? fmt::format("{}", std::lround(value)) : fmt::format("{:.6g}", value),
               fmt::format("{:.{}f}{}", value, row.decimals, row.suffix), ""});
        }
      }
      if (row.source == "display_modes")
        row.choices = caps.resolutions;

      std::erase_if(row.choices, [&](const Choice &choice) { return !caps.Allows(choice.only); });
      if (row.key == "native_temporal_upscaler" || row.key == "native_frame_generation")
      {
        const bool generation = row.key == "native_frame_generation";
        std::erase_if(row.choices, [&](const Choice &choice)
                      { return !caps.Supports(CvarValue(choice.value), generation); });
      }
      if (row.key == "user_language")
      {
        std::erase_if(row.choices, [](const Choice &choice)
                      { return std::ranges::find(kLanguages, choice.value) == std::end(kLanguages); });
      }
    }

    // keybind_<suffix> of mapping.toml for every pad button, as the launcher's pad picture.
    void AddBindings(std::vector<Row> &rows)
    {
      for (const auto &element : rex::launcher::bindings::PadElements())
      {
        for (const auto &key : element.keys)
        {
          Row row;
          row.page = "Bindings";
          row.file = "mapping";
          row.kind = RowKind::kKeybind;
          row.key = std::string("keybind_") + key.suffix;
          row.label = element.keys.size() > 1 ? fmt::format("{} {}", element.label, key.label)
                                              : std::string(element.label);
          row.help = "Keyboard and mouse keys for this gamepad input.";
          rows.push_back(std::move(row));
        }
      }
    }

    Row CompareRow()
    {
      Row row;
      row.page = "Graphics";
      row.kind = RowKind::kButton;
      row.label = "Compare graphics";
      row.help = "Drag the divider between the picture as it is and with another value. APPLY saves the one you choose.";
      return row;
    }
  } // namespace

  std::string CvarValue(std::string_view value)
  {
    if (!value.empty() && value.front() == '"')
    {
      try
      {
        return toml::parse("value = " + std::string(value))["value"].value_or(std::string(value));
      }
      catch (const toml::parse_error &)
      {
      }
    }
    return std::string(value);
  }

  std::vector<Row> Catalog(const Capabilities &caps, std::string &error)
  {
    rex::launcher::Manifest manifest;
    if (!rex::launcher::LoadManifest(rex::filesystem::GetExecutableFolder() / "launcher", manifest,
                                     error))
      return {};
    std::vector<Row> rows;
    for (auto &row : manifest.rows)
    {
      if (!Include(row))
        continue;
      if (row.key == "user_language")
        row.page = "Game";
      // The window follows at once, the video mode the game was told about does not.
      if (row.key == "resolution")
        row.restart = true;
      FillChoices(row, caps);
      if (!row.choices.empty())
        rows.push_back(std::move(row));
    }
    rows.push_back(CompareRow());
    AddBindings(rows);
    return rows;
  }
} // namespace fuse::settings
