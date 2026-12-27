#include "comparison.h"

#include <memory>
#include <mutex>
#include <utility>

#include "option.h"
#include "settling.h"
#include "viewer.h"

namespace fuse::settings::compare
{
  namespace
  {
    std::mutex mutex;
    std::unique_ptr<Viewer> viewer;
  } // namespace

  void Attach(rex::ui::ImGuiDrawer *drawer, rex::ui::ImmediateDrawer *textures,
              std::function<bool()> other_overlay)
  {
    if (!drawer || !textures)
      return;
    std::lock_guard lock(mutex);
    viewer = std::make_unique<Viewer>(drawer, *textures, std::move(other_overlay));
  }

  void Detach()
  {
    std::lock_guard lock(mutex);
    viewer.reset();
  }

  bool Active() { return Viewer::Active(); }

  void OnFrame() { Settling::CountFrame(); }

  bool Open(const Session &session)
  {
    std::lock_guard lock(mutex);
    if (!viewer || Active())
      return false;
    auto options = Options(session);
    if (options.empty())
      return false;
    viewer->Begin(std::move(options));
    return true;
  }

  std::optional<Selection> Take()
  {
    std::lock_guard lock(mutex);
    return viewer && !Active() ? viewer->Take() : std::nullopt;
  }
} // namespace fuse::settings::compare
