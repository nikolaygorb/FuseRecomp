#include "upscaler.h"

#include <fstream>
#include <string_view>

#include <rex/cvar.h>
#include <rex/filesystem.h>

namespace fuse::settings::compare
{
  namespace
  {
    std::string Provider() { return rex::cvar::GetFlagByName("native_temporal_upscaler"); }

    std::string_view ReportName(std::string_view provider)
    {
      return provider == "xess" ? "Intel XeSS" : provider == "dlss" ? "NVIDIA DLSS" : "AMD FSR";
    }
  } // namespace

  bool UpscalerSelected()
  {
    const auto provider = Provider();
    return !provider.empty() && provider != "off";
  }

  // The renderer keeps showing the plain picture while a provider starts or when it can't run;
  // only this one-line log tells.
  UpscalerReport ReadUpscalerReport()
  {
    std::ifstream file(rex::filesystem::GetExecutableFolder() / "logs" / "upscaler.log");
    if (!file)
      return {UpscalerState::kRunning, ""};
    std::string line;
    // The file is rewritten in place: without its line break the line may be incomplete.
    if (!std::getline(file, line) || file.eof())
      return {};
    const auto name = ReportName(Provider());
    if (!line.starts_with(name))
      return {};
    const auto state = std::string_view(line).substr(name.size());
    if (state.starts_with(" on, not used"))
      return {};
    const bool failed = state.starts_with(" unavailable") || state.starts_with(" failed");
    const auto gpu_name = line.rfind(", ");
    return {failed ? UpscalerState::kFailed : UpscalerState::kRunning, line.substr(0, gpu_name)};
  }
} // namespace fuse::settings::compare
