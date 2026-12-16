#include "movie_patch.h"

#include <algorithm>
#include <cstring>
#include <functional>
#include <string_view>

namespace fuse::settings::scaleform
{
  namespace
  {
    constexpr std::string_view kActions =
#include "as2/bytecode.inc"
        ;
    constexpr std::string_view kHudActions =
#include "as2/hud_bytecode.inc"
        ;

    constexpr size_t kHeaderSize = 8;
    constexpr size_t kMovieLimit = 16 * 1024 * 1024;
    constexpr uint16_t kTagEnd = 0, kTagShowFrame = 1, kTagDoAction = 12;
    // lobby.Options' class definition: in the lobby and the pause movie only.
    // A literal's length: the embedded zeros count, the terminator does not.
    constexpr char kOptionsName[] = "\0lobby\0Object\0Options\0";
    constexpr std::string_view kOptionsClass{kOptionsName, sizeof(kOptionsName) - 1};
    static_assert(kOptionsClass.size() == 22);
    // The HUD movie's (HUD.swf) frame function InitHealth, in its constant pool: in no other movie.
    constexpr char kHudName[] = "\0InitHealth\0";
    constexpr std::string_view kHudFunction{kHudName, sizeof(kHudName) - 1};

    uint32_t LittleEndian(const uint8_t *bytes, size_t width)
    {
      uint32_t value = 0;
      for (size_t index = 0; index < width; ++index)
        value |= uint32_t(bytes[index]) << (8 * index);
      return value;
    }

    void PutWord(uint8_t *bytes, uint32_t value)
    {
      for (size_t index = 0; index < 4; ++index)
        bytes[index] = uint8_t(value >> (8 * index));
    }

    // The offset of the first ShowFrame tag of the main timeline, or 0.
    size_t FirstShowFrame(std::span<const uint8_t> movie)
    {
      // The stage rectangle's bit fields, then frame rate and frame count.
      size_t cursor = kHeaderSize + (5 + 4 * (movie[kHeaderSize] >> 3) + 7) / 8 + 4;
      while (cursor + 2 <= movie.size())
      {
        const auto record = LittleEndian(movie.data() + cursor, 2);
        const auto kind = uint16_t(record >> 6);
        size_t body = cursor + 2, size = record & 63;
        if (size == 63)
        {
          if (body + 4 > movie.size())
            return 0;
          size = LittleEndian(movie.data() + body, 4);
          body += 4;
        }
        if (kind == kTagShowFrame)
          return cursor;
        if (kind == kTagEnd || size > movie.size() - body)
          return 0;
        cursor = body + size;
      }
      return 0;
    }

    std::vector<uint8_t> DecodeActions(std::string_view encoded)
    {
      constexpr std::string_view alphabet =
          "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
      std::vector<uint8_t> actions;
      uint32_t bits = 0;
      unsigned queued = 0;
      for (const char digit : encoded)
      {
        if (digit == '=')
          break;
        const auto value = alphabet.find(digit);
        if (value == std::string_view::npos)
          return {};
        bits = (bits << 6) | uint32_t(value);
        queued += 6;
        if (queued >= 8)
          actions.push_back(uint8_t(bits >> (queued -= 8)));
      }
      return actions;
    }
    // An uncompressed SWF of its declared length that holds `marker`.
    bool Holds(std::span<const uint8_t> movie, std::string_view marker)
    {
      if (movie.size() <= kHeaderSize || movie.size() > kMovieLimit ||
          std::memcmp(movie.data(), "FWS", 3) != 0 || LittleEndian(movie.data() + 4, 4) != movie.size())
        return false;
      const std::string_view text(reinterpret_cast<const char *>(movie.data()), movie.size());
      return std::search(text.begin(), text.end(),
                         std::boyer_moore_horspool_searcher(marker.begin(), marker.end())) != text.end();
    }

    // The movie with a DoAction tag of `actions` at the end of its first frame.
    std::vector<uint8_t> AddFrameActions(std::span<const uint8_t> movie, const std::vector<uint8_t> &actions)
    {
      const auto show_frame = FirstShowFrame(movie);
      if (!show_frame || actions.empty())
        return {};

      // DoAction, long form: the actions and their closing ActionEnd.
      std::vector<uint8_t> tag(6);
      tag[0] = uint8_t((kTagDoAction << 6) | 63);
      tag[1] = uint8_t(kTagDoAction >> 2);
      PutWord(tag.data() + 2, uint32_t(actions.size() + 1));
      tag.insert(tag.end(), actions.begin(), actions.end());
      tag.push_back(0);

      std::vector<uint8_t> patched;
      patched.reserve(movie.size() + tag.size());
      patched.insert(patched.end(), movie.begin(), movie.begin() + show_frame);
      patched.insert(patched.end(), tag.begin(), tag.end());
      patched.insert(patched.end(), movie.begin() + show_frame, movie.end());
      PutWord(patched.data() + 4, uint32_t(patched.size()));
      return patched;
    }
  } // namespace

  std::vector<uint8_t> PatchMenuMovie(std::span<const uint8_t> movie)
  {
    if (!Holds(movie, kOptionsClass))
      return {};
    static const auto actions = DecodeActions(kActions);
    return AddFrameActions(movie, actions);
  }

  std::vector<uint8_t> PatchHudMovie(std::span<const uint8_t> movie)
  {
    if (!Holds(movie, kHudFunction))
      return {};
    static const auto actions = DecodeActions(kHudActions);
    return AddFrameActions(movie, actions);
  }
} // namespace fuse::settings::scaleform
