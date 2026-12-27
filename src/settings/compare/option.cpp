#include "option.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <string_view>

#include <rex/cvar.h>

#include "upscaler.h"

namespace fuse::settings::compare
{
  namespace
  {
    constexpr std::string_view kUpscaler = "native_temporal_upscaler", kMode = "native_scene_upscale",
                               kAnisotropy = "anisotropic_override";
    constexpr std::string_view kCompared[] = {kUpscaler, kMode, kAnisotropy};

    double ResolutionScale()
    {
      const auto number = [](const char *key)
      { return std::strtod(rex::cvar::GetFlagByName(key).c_str(), nullptr); };
      const double native = number("native_resolution_scale");
      return native > 0 ? native : number("resolution_scale");
    }

    size_t Alternative(const Option &option)
    {
      // The ends of the filtering scale differ the most.
      if (option.key == kAnisotropy)
        return option.before + 1 == option.choices.size() ? 0 : option.choices.size() - 1;
      return option.before == 0 ? 1 : 0;
    }

    bool Comparable(const Session &session, const Entry &entry)
    {
      if (std::ranges::find(kCompared, entry.row.key) == std::end(kCompared) || entry.Restart() ||
          entry.row.choices.size() < 2 || !session.Enabled(entry))
        return false;
      // The modes need the upscaler to run already (not only in the draft), and draw the same
      // picture without a scale to upscale to.
      return entry.row.key != kMode || (UpscalerSelected() && ResolutionScale() > 1);
    }
  } // namespace

  std::vector<Option> Options(const Session &session)
  {
    std::vector<Option> options;
    for (const auto &entry : session.Entries())
    {
      if (!Comparable(session, entry))
        continue;
      Option option{entry.row.key, entry.row.label, entry.row.choices};
      const auto live = std::ranges::find_if(option.choices, [value = LiveValue(option.key)](const Choice &choice)
                                             { return rex::launcher::SameValue(choice.value, value); });
      if (live == option.choices.end())
        continue;
      option.before = size_t(live - option.choices.begin());
      option.after = entry.ChoiceIndex();
      option.drafted = option.after != option.before;
      if (!option.drafted)
        option.after = Alternative(option);
      option.temporal = option.key != kAnisotropy;
      for (auto &choice : option.choices)
        choice.value = CvarValue(choice.value);
      options.push_back(std::move(option));
    }
    return options;
  }
} // namespace fuse::settings::compare
