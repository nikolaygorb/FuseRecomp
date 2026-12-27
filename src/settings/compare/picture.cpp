#include "picture.h"

#include <cstring>
#include <exception>

#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/ui/presenter.h>

namespace fuse::settings::compare
{
  namespace
  {
    constexpr uint32_t kSideLimit = 8192;
    constexpr uint64_t kPixelLimit = 24ull * 1024 * 1024;
    constexpr size_t kPixelSize = 4;

    bool Valid(const rex::ui::RawImage &frame)
    {
      const size_t row = size_t(frame.width) * kPixelSize;
      return frame.width && frame.height && frame.width <= kSideLimit && frame.height <= kSideLimit &&
             uint64_t(frame.width) * frame.height <= kPixelLimit && frame.stride >= row &&
             frame.data.size() >= row &&
             (frame.height == 1 || frame.stride <= (frame.data.size() - row) / (frame.height - 1));
    }

    // A texture takes RGBA rows without padding; a frame is RGBX, its fourth byte undefined.
    void Pack(rex::ui::RawImage &frame)
    {
      const size_t row = size_t(frame.width) * kPixelSize;
      for (uint32_t y = 0; y < frame.height; ++y)
      {
        auto *target = frame.data.data() + row * y;
        if (frame.stride != row)
          std::memmove(target, frame.data.data() + frame.stride * y, row);
        for (size_t alpha = kPixelSize - 1; alpha < row; alpha += kPixelSize)
          target[alpha] = 255;
      }
    }
  } // namespace

  Picture CaptureFrame(rex::ui::ImmediateDrawer &drawer)
  {
    auto *runtime = rex::Runtime::instance();
    auto *graphics = runtime ? runtime->graphics_system() : nullptr;
    auto *presenter = graphics ? graphics->presenter() : nullptr;
    try
    {
      rex::ui::RawImage frame;
      if (!presenter || !presenter->CaptureGuestOutput(frame) || !Valid(frame))
        return {};
      Pack(frame);
      return drawer.CreateTexture(frame.width, frame.height, rex::ui::ImmediateTextureFilter::kLinear, false,
                                  frame.data.data());
    }
    catch (const std::exception &error)
    {
      REXLOG_WARN("Compare graphics: {}", error.what());
      return {};
    }
  }
} // namespace fuse::settings::compare
