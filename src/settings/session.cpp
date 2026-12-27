#include "model.h"

#include <algorithm>
#include <cmath>

#include <fmt/format.h>
#include <rex/cvar.h>

#include "launcher/launcher_bindings.h"
#include "utils.h"

namespace fuse::settings
{
  namespace
  {
    // The menu font has ASCII only, and tabs / line breaks separate the protocol's fields.
    std::string MenuText(std::string_view text)
    {
      static constexpr std::pair<std::string_view, std::string_view> kReplace[] = {
          {"\xC3\x97", "x"},     {"\xC2\xB0", " deg"}, {"\xC2\xB5", "u"},  {"\xE2\x80\xA6", "..."},
          {"\xE2\x80\x93", "-"}, {"\xE2\x80\x94", "-"}, {"\xE2\x80\x99", "'"}};
      std::string result;
      for (size_t at = 0; at < text.size();)
      {
        const auto found = std::ranges::find_if(kReplace, [&](const auto &pair)
                                                { return text.substr(at).starts_with(pair.first); });
        if (found != std::end(kReplace))
        {
          result += found->second;
          at += found->first.size();
          continue;
        }
        const auto c = static_cast<unsigned char>(text[at++]);
        if (c == '\t' || c == '\n' || c == '\r')
          result += ' ';
        else if (c < 0x80)
          result += char(c);
      }
      return result;
    }

    // The menu's help line has room for a few lines: whole sentences up to `limit` characters
    // (the launcher shows the rest).
    std::string FirstSentences(std::string text, size_t limit)
    {
      if (text.size() <= limit)
        return text;
      const auto end = text.rfind(". ", limit);
      if (end != std::string::npos)
        return text.substr(0, end + 1);
      const auto space = text.rfind(' ', limit);
      return text.substr(0, space == std::string::npos ? limit : space) + "...";
    }

    std::string KeysText(const ValueText &value)
    {
      std::string text;
      for (const auto &key : rex::launcher::bindings::KeyList(value))
        text += (text.empty() ? "" : ", ") + rex::launcher::bindings::PrettyKey(key);
      return text.empty() ? "Unbound" : text;
    }
  } // namespace

  ValueText LiveValue(const std::string &key)
  {
    const auto *flag = rex::cvar::GetFlagInfo(key);
    const auto value = rex::cvar::GetFlagByName(key);
    return flag && flag->type == rex::cvar::FlagType::String ? rex::launcher::QuoteString(value) : value;
  }

  bool Entry::Restart() const
  {
    const auto *flag = rex::cvar::GetFlagInfo(row.key);
    return row.restart || (flag && flag->lifecycle != rex::cvar::Lifecycle::kHotReload);
  }

  bool Entry::Changed() const { return !rex::launcher::SameValue(saved, selected); }

  bool Entry::Pending() const
  {
    return Restart() && !rex::launcher::SameValue(selected, running);
  }

  size_t Entry::ChoiceIndex() const
  {
    const auto found = std::ranges::find_if(row.choices, [&](const Choice &choice)
                                            { return rex::launcher::SameValue(choice.value, selected); });
    return size_t(found - row.choices.begin());
  }

  bool Session::Open(bool paused)
  {
    paused_ = paused;
    entries_.clear();
    status_.clear();
    if (!Available(status_))
      return false;
    rex::launcher::Settings files;
    files.Load(utils::SettingsDir(), {"hardware", "mapping"}, true);
    for (auto &row : Catalog(ProbeCapabilities(), status_))
    {
      if (row.kind == RowKind::kButton)
      {
        entries_.emplace_back().row = std::move(row);
        continue;
      }
      if (!rex::cvar::GetFlagInfo(row.key))
        continue;
      auto running = LiveValue(row.key);
      auto stored = files.Get(row.file, row.key).value_or(running);
      Entry entry{std::move(row), running, stored, stored};
      // Live settings show what the game uses (an F4 overlay edit included).
      if (!entry.Restart())
        entry.saved = entry.selected = std::move(running);
      // A value of the files that isn't one of the choices stays selectable.
      if (entry.row.kind != RowKind::kKeybind && entry.ChoiceIndex() == entry.row.choices.size())
        entry.row.choices.push_back({entry.selected, CvarValue(entry.selected), ""});
      entries_.push_back(std::move(entry));
    }
    if (entries_.empty() && status_.empty())
      status_ = "No settings found in launcher/launcher.toml.";
    return !entries_.empty();
  }

  bool Session::Dirty() const { return std::ranges::any_of(entries_, &Entry::Changed); }

  bool Session::PendingRestart() const { return std::ranges::any_of(entries_, &Entry::Pending); }

  void Session::Discard()
  {
    for (auto &entry : entries_)
      entry.selected = entry.saved;
    status_ = "Changes discarded.";
  }

  bool Session::Matches(const Condition &condition) const
  {
    if (!condition.any.empty())
      return std::ranges::any_of(condition.any, [&](const Condition &item) { return Matches(item); });
    if (condition.key.empty())
      return true;
    const auto entry = std::ranges::find_if(entries_, [&](const Entry &item)
                                            { return item.row.key == condition.key; });
    const auto current = entry == entries_.end() ? rex::cvar::GetFlagByName(condition.key)
                                                 : CvarValue(entry->selected);
    return current == CvarValue(condition.value);
  }

  std::string_view Session::LockReason(const Entry &entry) const
  {
    if (entry.row.kind == RowKind::kKeybind)
      return {};
    if (entry.row.kind == RowKind::kButton)
      return paused_ ? "" : "Available while the game is paused.";
    if (entry.row.choices.size() < 2)
      return "No other choice on this PC.";
    if (!Matches(entry.row.enable_if))
    {
      if (entry.row.key == "native_fsr_sharpness")
        return "Select an FSR upscaler first.";
      if (entry.row.key == "native_scene_upscale")
        return "Select an upscaler first.";
      if (entry.row.key == "present_fsr_sharpness_reduction")
        return "Select the FSR 1 simple upscaler first.";
      if (entry.row.key == "present_cas_additional_sharpness")
        return "Select the CAS simple upscaler first.";
      return "Locked by another setting.";
    }
    if (entry.row.lock_if.set() && Matches(entry.row.lock_if))
      return "Locked by another setting.";
    return {};
  }

  std::vector<size_t> Session::PageEntries(std::string_view page) const
  {
    std::vector<size_t> indices;
    for (size_t index = 0; index < entries_.size(); ++index)
    {
      const auto &row = entries_[index].row;
      if (row.page == page && Matches(row.visible_if) && !(row.hide_if.set() && Matches(row.hide_if)))
        indices.push_back(index);
    }
    return indices;
  }

  Entry *Session::At(std::string_view page, size_t index)
  {
    const auto indices = PageEntries(page);
    return index < indices.size() ? &entries_[indices[index]] : nullptr;
  }

  const Entry *Session::At(std::string_view page, size_t index) const
  {
    const auto indices = PageEntries(page);
    return index < indices.size() ? &entries_[indices[index]] : nullptr;
  }

  std::string Session::Describe(const Entry &entry) const
  {
    const auto &choices = entry.row.choices;
    const auto index = entry.ChoiceIndex();
    char kind = 'c';
    std::string value, level = fmt::format("{}", index);
    switch (entry.row.kind)
    {
    case RowKind::kKeybind:
      kind = 'b';
      value = KeysText(entry.selected);
      level = "0";
      break;
    case RowKind::kToggle:
      kind = 't';
      level = index == 1 ? "1" : "0";
      break;
    case RowKind::kSlider:
      kind = 's';
      level = fmt::format("{:.3f}", choices.size() > 1 ? double(index) / double(choices.size() - 1) : 0.0);
      break;
    case RowKind::kButton:
      kind = 'a';
      break;
    default:
      break;
    }
    if (value.empty())
      value = index < choices.size() ? choices[index].label : CvarValue(entry.selected);
    const auto mark = !entry.Restart() ? "" : entry.Pending() ? "**" : "*";
    return fmt::format("{}\t{}\t{}\t{}\t{}\t{}", MenuText(entry.row.label), kind, MenuText(value), level,
                       Enabled(entry) ? 1 : 0, mark);
  }

  std::string Session::Page(std::string_view page) const
  {
    std::string result;
    for (const auto index : PageEntries(page))
    {
      if (!result.empty())
        result += '\n';
      result += Describe(entries_[index]);
    }
    return result;
  }

  std::string Session::Help(std::string_view page, size_t index) const
  {
    const auto *entry = At(page, index);
    if (!entry)
      return {};
    std::string status(LockReason(*entry));
    if (status.empty() && entry->Pending())
      status = entry->Changed() ? "Takes effect after APPLY and a restart of the game."
                                : "Restart the game to use this.";
    else if (status.empty() && entry->Restart())
      status = "Takes effect after a restart of the game.";
    else if (status.empty() && entry->row.kind == RowKind::kKeybind && entry->Changed())
      status = "Takes effect after APPLY.";
    constexpr size_t kHelpLimit = 200;
    const auto help = FirstSentences(MenuText(entry->row.help), kHelpLimit);
    return status.empty() ? help : help.empty() ? status : status + "\n" + help;
  }

  bool Session::Move(std::string_view page, size_t index, int direction)
  {
    auto *entry = At(page, index);
    if (!entry || entry->row.choices.empty() || !Enabled(*entry))
      return false;
    const auto &choices = entry->row.choices;
    const auto count = choices.size();
    const auto current = std::min(entry->ChoiceIndex(), count - 1);
    size_t next;
    if (entry->row.kind == RowKind::kSlider)
      next = direction < 0 ? (current == 0 ? 0 : current - 1) : std::min(current + 1, count - 1);
    else
      next = (current + (direction < 0 ? count - 1 : 1)) % count;
    if (next == entry->ChoiceIndex())
      return false;
    entry->selected = choices[next].value;
    status_.clear();
    return true;
  }

  bool Session::SetFraction(std::string_view page, size_t index, double fraction)
  {
    auto *entry = At(page, index);
    if (!entry || entry->row.kind != RowKind::kSlider || !Enabled(*entry) || !std::isfinite(fraction))
      return false;
    const auto &choices = entry->row.choices;
    const auto next = size_t(std::lround(std::clamp(fraction, 0.0, 1.0) * double(choices.size() - 1)));
    if (next == entry->ChoiceIndex())
      return false;
    entry->selected = choices[next].value;
    status_.clear();
    return true;
  }

  void Session::Select(const Selection &selection)
  {
    const auto entry = std::ranges::find_if(entries_, [&](const Entry &item)
                                            { return item.row.key == selection.key; });
    if (entry == entries_.end() || selection.choice >= entry->row.choices.size())
      return;
    entry->selected = entry->row.choices[selection.choice].value;
    status_.clear();
  }

  bool Session::CanBind(size_t index) const
  {
    const auto *entry = At("Bindings", index);
    return entry && entry->row.key.starts_with("keybind_");
  }

  bool Session::SetBinding(size_t index, std::string_view key, bool append)
  {
    if (!CanBind(index))
      return false;
    auto &entry = *At("Bindings", index);
    auto keys = append ? rex::launcher::bindings::KeyList(entry.selected) : std::vector<std::string>{};
    if (!key.empty() && std::ranges::find(keys, key) == keys.end())
    {
      if (keys.size() >= 8)
      {
        status_ = "This input already has 8 keys.";
        return false;
      }
      keys.emplace_back(key);
    }
    entry.selected = rex::launcher::bindings::KeyListValue(keys);
    status_.clear();
    return true;
  }
} // namespace fuse::settings
