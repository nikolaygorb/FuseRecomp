#include "config_transaction.h"

namespace fuse::settings
{
  bool ConfigTransaction::Write(const std::string &file,
                                const std::vector<rex::cvar::ConfigEdit> &changes, std::string &error)
  {
    rex::launcher::Settings latest;
    latest.Load(directory_, {file}, true);
    if (!latest.Validate({file}, error))
      return false;
    std::vector<KeyChange> keys;
    for (const auto &change : changes)
      keys.push_back({change, latest.Get(file, change.name)});
    if (!latest.Write(file, changes, error))
      return false;
    written_.emplace_back(file, std::move(keys));
    return true;
  }

  void ConfigTransaction::Rollback(std::string &status)
  {
    for (auto file = written_.rbegin(); file != written_.rend(); ++file)
    {
      const auto &[name, keys] = *file;
      rex::launcher::Settings latest;
      latest.Load(directory_, {name}, true);
      std::string error;
      if (!latest.Validate({name}, error))
      {
        status += " Could not restore " + name + ".toml.";
        continue;
      }
      std::vector<rex::cvar::ConfigEdit> restores;
      std::vector<std::string> removals;
      bool conflict = false;
      for (const auto &key : keys)
      {
        const auto current = latest.Get(name, key.written.name);
        if (!current || !rex::launcher::SameValue(*current, key.written.value))
        {
          conflict = true;
          continue;
        }
        if (key.before)
          restores.push_back({key.written.name, *key.before});
        else
          removals.push_back(key.written.name);
      }
      if (conflict)
        status += " Kept an edit made outside the game.";
      if ((!restores.empty() || !removals.empty()) && !latest.Write(name, restores, error, removals))
        status += " Could not restore " + name + ".toml.";
    }
    written_.clear();
  }
} // namespace fuse::settings
