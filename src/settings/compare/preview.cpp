#include "preview.h"

#include <utility>

#include <rex/cvar.h>
#include <rex/logging.h>

namespace fuse::settings::compare
{
  bool Preview::Apply(const Option &option)
  {
    Restore();
    if (!rex::cvar::SetFlagByName(option.key, option.After()))
      return false;
    change_ = Change{option.key, option.Before(), rex::cvar::GetFlagByName(option.key)};
    return change_->after == option.After();
  }

  void Preview::Restore()
  {
    const auto change = std::exchange(change_, std::nullopt);
    // An edit made meanwhile elsewhere (F4 overlay, console) wins.
    if (!change || rex::cvar::GetFlagByName(change->key) != change->after)
      return;
    if (!rex::cvar::SetFlagByName(change->key, change->before))
      REXLOG_ERROR("Compare graphics: couldn't restore {}", change->key);
  }
} // namespace fuse::settings::compare
