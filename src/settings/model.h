#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "launcher/launcher_settings.h"

namespace fuse::settings
{
  using rex::launcher::Choice;
  using rex::launcher::Condition;
  using rex::launcher::Row;
  using rex::launcher::RowKind;
  using rex::launcher::ValueText;

  // What this machine and build can do: filters the choices of the rows.
  struct Capabilities
  {
    bool fsr3 = false, fsr4 = false, fg3 = false, fg4 = false;
    bool xess = false, dlss = false, dlss_fg = false;
    std::vector<Choice> resolutions;

    // A choice's `only` condition ("windows", "fsr4:upscaler", "file:<dll>", a|b).
    bool Allows(const std::string &condition) const;
    // An upscaler / frame generation provider ("fsr3", "xess", ...); "off" always.
    bool Supports(std::string_view provider, bool frame_generation) const;
  };
  Capabilities ProbeCapabilities();

  // The menu's preconditions: the native renderer runs and both settings files exist and
  // parse. reason: why not, for the menu.
  bool Available(std::string &reason);

  // The rows the menu shows, with their choices for this machine.
  std::vector<Row> Catalog(const Capabilities &caps, std::string &error);

  // A settings file value as the cvar takes it: "\"fsr3\"" -> fsr3.
  std::string CvarValue(std::string_view value);
  // What the game uses now, as a settings file value.
  ValueText LiveValue(const std::string &key);

  struct Entry
  {
    Row row;
    ValueText running;  // what the game uses now
    ValueText saved;    // what the settings file holds
    ValueText selected; // what the menu shows

    bool Restart() const;  // takes effect after a restart
    bool Changed() const;  // not saved yet
    bool Pending() const;  // saved or selected, waiting for a restart
    size_t ChoiceIndex() const; // row.choices.size() when not one of them
  };

  struct Selection
  {
    std::string key;
    size_t choice;
  };

  // One visit of the PC screen. All calls come from the game's UI thread.
  class Session
  {
  public:
    bool Open(bool paused);
    bool Dirty() const;
    bool PendingRestart() const;
    bool Apply();   // persistence.cpp
    void Discard();

    // FusePcSettings "page": one line per row, fields separated by tabs:
    // label, kind (t toggle, s slider, c choice, b binding, a action), value, level (toggle 0/1, slider
    // 0..1, choice index), enabled (1/0), restart mark ("", "*", "**").
    std::string Page(std::string_view page) const;
    std::string Help(std::string_view page, size_t index) const;
    bool Move(std::string_view page, size_t index, int direction);
    bool SetFraction(std::string_view page, size_t index, double fraction);
    void Select(const Selection &selection);
    // Bindings page rows. key empty: clear.
    bool CanBind(size_t index) const;
    bool SetBinding(size_t index, std::string_view key, bool append);

    const std::vector<Entry> &Entries() const { return entries_; }
    bool Enabled(const Entry &entry) const { return LockReason(entry).empty(); }
    const std::string &Status() const { return status_; }

  private:
    std::vector<size_t> PageEntries(std::string_view page) const;
    Entry *At(std::string_view page, size_t index);
    const Entry *At(std::string_view page, size_t index) const;
    bool Matches(const Condition &condition) const;
    std::string_view LockReason(const Entry &entry) const;
    std::string Describe(const Entry &entry) const;

    std::vector<Entry> entries_;
    bool paused_ = false;
    std::string status_;
  };
} // namespace fuse::settings
