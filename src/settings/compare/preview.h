#pragma once

#include <optional>
#include <string>

#include "option.h"

namespace fuse::settings::compare
{
  // A live setting changed for one picture only.
  class Preview
  {
  public:
    ~Preview() { Restore(); }
    bool Apply(const Option &option);
    void Restore();

  private:
    struct Change
    {
      std::string key, before, after;
    };
    std::optional<Change> change_;
  };
} // namespace fuse::settings::compare
