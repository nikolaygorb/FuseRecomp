#include "model.h"

#include <map>

#include <rex/cvar.h>

#include "config_transaction.h"
#include "utils.h"

namespace fuse::settings
{
  bool Session::Apply()
  {
    if (!Available(status_))
      return false;

    std::map<std::string, std::vector<rex::cvar::ConfigEdit>> edits;
    for (const auto &entry : entries_)
    {
      if (entry.Changed())
        edits[entry.row.file].push_back({entry.row.key, entry.selected});
    }
    if (edits.empty())
    {
      status_ = "No changes.";
      return true;
    }

    // Files first, then the live cvars; a failure undoes both.
    ConfigTransaction transaction(utils::SettingsDir());
    std::vector<std::pair<std::string, std::string>> applied;
    const auto rollback = [&]
    {
      for (auto it = applied.rbegin(); it != applied.rend(); ++it)
      {
        if (!rex::cvar::SetFlagByName(it->first, it->second))
          status_ += " Could not restore " + it->first + ".";
      }
      transaction.Rollback(status_);
    };
    for (const auto &[file, edit] : edits)
    {
      if (!transaction.Write(file, edit, status_))
      {
        rollback();
        return false;
      }
    }
    for (const auto &entry : entries_)
    {
      if (!entry.Changed() || entry.Restart())
        continue;
      const auto old = rex::cvar::GetFlagByName(entry.row.key);
      if (!rex::cvar::SetFlagByName(entry.row.key, CvarValue(entry.selected)))
      {
        status_ = "Could not apply " + entry.row.label + ".";
        rollback();
        return false;
      }
      applied.emplace_back(entry.row.key, old);
    }

    for (auto &entry : entries_)
    {
      entry.saved = entry.selected;
      if (!entry.Restart())
        entry.running = entry.selected;
    }
    status_ = PendingRestart() ? "Saved. Restart the game for the changes marked **."
                               : "Saved and applied.";
    return true;
  }
} // namespace fuse::settings
