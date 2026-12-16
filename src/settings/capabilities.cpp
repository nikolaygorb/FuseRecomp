#include "model.h"

#include <set>
#include <utility>

#include <fmt/format.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/ui/displays.h>
#include <rex/ui/vulkan/device.h>
#include <rex/ui/vulkan/fsr_versions.h>
#include <rex/ui/vulkan/provider.h>

#include "utils.h"

namespace fuse::settings
{
  namespace
  {
    // A DLL next to the exe whose name starts with `name`.
    bool Component(const std::string &name)
    {
      std::error_code error;
      for (const auto &file :
           std::filesystem::directory_iterator(rex::filesystem::GetExecutableFolder(), error))
      {
        if (file.path().filename().string().starts_with(name))
          return true;
      }
      return false;
    }

    rex::system::IGraphicsSystem *Graphics()
    {
      auto *runtime = rex::Runtime::instance();
      return runtime ? runtime->graphics_system() : nullptr;
    }

    // The monitor the game runs on (the `monitor` cvar, 0 = the main one).
    const rex::ui::DisplayInfo *GameDisplay(const std::vector<rex::ui::DisplayInfo> &displays)
    {
      const auto monitor =
          int(rex::launcher::ValueNumber(rex::cvar::GetFlagByName("monitor")).value_or(0.0));
      if (monitor >= 1 && size_t(monitor) <= displays.size())
        return &displays[size_t(monitor) - 1];
      for (const auto &display : displays)
      {
        if (display.primary)
          return &display;
      }
      return displays.empty() ? nullptr : &displays.front();
    }
  } // namespace

  bool Capabilities::Allows(const std::string &condition) const
  {
    if (condition.empty())
      return true;
    if (const auto split = condition.find('|'); split != std::string::npos)
      return Allows(condition.substr(0, split)) || Allows(condition.substr(split + 1));
#ifdef _WIN32
    if (condition == "windows")
      return true;
    if (condition == "linux")
      return false;
#else
    if (condition == "windows")
      return false;
    if (condition == "linux")
      return true;
#endif
    if (condition == "fsr4:upscaler")
      return fsr4;
    if (condition == "fsr4:frame_generation")
      return fg4;
    if (condition == "xess:upscaler")
      return xess;
    if (condition == "dlss:upscaler")
      return dlss;
    if (condition == "dlss:frame_generation")
      return dlss_fg;
    if (condition == "file:amd_fidelityfx_upscaler_vk")
      return fsr3 || fsr4;
    if (condition == "file:amd_fidelityfx_framegeneration_vk")
      return fg3 || fg4;
    if (condition == "file:libxess")
      return xess;
    if (condition == "file:nvngx_dlss")
      return dlss;
    if (condition == "file:nvngx_dlssg")
      return dlss_fg;
    if (condition.starts_with("file:"))
      return Component(condition.substr(5));
    return false;
  }

  bool Capabilities::Supports(std::string_view provider, bool frame_generation) const
  {
    if (provider == "fsr3")
      return frame_generation ? fg3 : fsr3;
    if (provider == "fsr4")
      return frame_generation ? fg4 : fsr4;
    if (provider == "xess")
      return !frame_generation && xess;
    if (provider == "dlss")
      return frame_generation ? dlss_fg : dlss;
    return true;
  }

  Capabilities ProbeCapabilities()
  {
    Capabilities caps;
    auto *graphics = Graphics();
    auto *provider =
        graphics ? dynamic_cast<rex::ui::vulkan::VulkanProvider *>(graphics->provider()) : nullptr;
    if (auto *device = provider ? provider->vulkan_device() : nullptr)
    {
      caps.xess = device->xess_ready();
      caps.dlss = device->ngx_sr_ready();
      caps.dlss_fg = device->ngx_fg_ready();
      rex::ui::vulkan::FsrVersions versions;
      std::string reason;
      if (rex::ui::vulkan::QueryFsrVersions(*device, versions, reason))
      {
        caps.fsr3 = rex::ui::vulkan::FsrHasMajor(versions.upscaler, 3);
        caps.fsr4 = rex::ui::vulkan::FsrHasMajor(versions.upscaler, 4);
        caps.fg3 = rex::ui::vulkan::FsrHasMajor(versions.frame_generation, 3);
        caps.fg4 = rex::ui::vulkan::FsrHasMajor(versions.frame_generation, 4);
      }
    }

    caps.resolutions.push_back({"\"\"", "Default", ""});
    const auto displays = rex::ui::EnumerateDisplays();
    std::set<std::pair<int, int>> sizes;
    if (const auto *display = GameDisplay(displays))
    {
      for (const auto &mode : display->modes)
      {
        if (mode.width >= 640 && mode.height >= 480)
          sizes.emplace(mode.width, mode.height);
      }
    }
    for (const auto &[width, height] : sizes)
    {
      auto label = fmt::format("{}x{}", width, height);
      caps.resolutions.push_back({rex::launcher::QuoteString(label), label, ""});
    }
    return caps;
  }

  bool Available(std::string &reason)
  {
    auto *graphics = Graphics();
    if (!graphics || graphics->GetTitleSceneProtocolVersion() == 0)
    {
      reason = "PC Settings need the Native renderer (Graphics > Renderer in the launcher).";
      return false;
    }
    static const std::vector<std::string> files = {"hardware", "mapping"};
    rex::launcher::Settings settings;
    settings.Load(utils::SettingsDir(), files, true);
    std::string error;
    if (!settings.Validate(files, error))
    {
      reason = "PC Settings need settings/hardware.toml and settings/mapping.toml: " + error;
      return false;
    }
    return true;
  }
} // namespace fuse::settings
