// settings_reader.h - finding a game function that reads named settings, from the names it is called with (pure logic,
// unit tested).
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gamedata {

// A section of the game's executable as loaded: offsets are relative to the image base (RVAs).
struct Section {
    std::uint32_t begin = 0;
    std::uint32_t size = 0;
    bool code = false;  // executable: searched for the calls
};

// The game reads named values through a few shared functions, each called as
//   lea rdx, [rip + name]   ; 48 8D 15 disp32, the name as the second argument
//   ...                     ; a few instructions setting the other arguments
//   call reader             ; E8 rel32
// The reader is the function every call with these names goes to; the names must all agree on it (a name passed to two
// different functions gives nothing). The method is the dirttown-vr-mod project's (MIT licence).
class SettingsReaderSearch {
  public:
    SettingsReaderSearch(const unsigned char *image, std::size_t imageSize, std::vector<Section> sections)
        : image_(image), size_(imageSize), sections_(std::move(sections)) {}

    // The reader's offset in the image, if all the names are passed to one and the same function.
    std::optional<std::uint32_t> find(std::initializer_list<const char *> names) const {
        std::optional<std::uint32_t> reader;
        for (const char *name : names) {
            const std::optional<std::uint32_t> call = callAfterName(name);
            if (!call || (reader && *reader != *call)) {
                return std::nullopt;
            }
            reader = call;
        }
        return reader;
    }

  private:
    static constexpr std::size_t kLeaBytes = 7;     // 48 8D 15 disp32
    static constexpr std::size_t kCallBytes = 5;    // E8 rel32
    static constexpr std::size_t kCallWithin = 12;  // bytes after the lea where the call may start
    static constexpr unsigned char kRex = 0x48;
    static constexpr unsigned char kLea = 0x8D;
    static constexpr unsigned char kRdxRip = 0x15;
    static constexpr unsigned char kCall = 0xE8;

    std::int32_t displacement(std::size_t offset) const {
        std::int32_t value = 0;
        std::memcpy(&value, image_ + offset, sizeof value);
        return value;
    }

    // Inside one section of the image: only those parts of a loaded image are certain to be readable.
    bool inSection(std::int64_t offset, std::size_t bytes) const {
        return std::any_of(sections_.begin(), sections_.end(), [offset, bytes](const Section &section) {
            return offset >= section.begin &&
                   static_cast<std::size_t>(offset) + bytes <= section.begin + std::size_t{section.size};
        });
    }

    // Does the image hold "\0name\0" at `offset` (a whole string, not the end of a longer one)?
    bool nameAt(std::int64_t offset, const std::string &key) const {
        return offset > 0 && static_cast<std::size_t>(offset) - 1 + key.size() <= size_ &&
               inSection(offset - 1, key.size()) && std::memcmp(image_ + offset - 1, key.data(), key.size()) == 0;
    }

    // The function the call after this lea goes to, or nothing when there is no call close after it.
    std::optional<std::uint32_t> callAfter(std::size_t lea) const {
        for (std::size_t at = lea + kLeaBytes; at < lea + kLeaBytes + kCallWithin && at + kCallBytes <= size_; at++) {
            if (image_[at] != kCall) {
                continue;
            }
            const std::int64_t target = static_cast<std::int64_t>(at + kCallBytes) + displacement(at + 1);
            if (target <= 0 || target >= static_cast<std::int64_t>(size_)) {
                return std::nullopt;
            }
            return static_cast<std::uint32_t>(target);
        }
        return std::nullopt;
    }

    std::optional<std::uint32_t> callAfterName(const char *name) const {
        std::string key(1, '\0');
        key += name;
        key += '\0';
        std::optional<std::uint32_t> found;
        for (const Section &section : sections_) {
            if (!section.code) {
                continue;
            }
            const std::size_t end = std::min<std::size_t>(section.begin + std::size_t{section.size}, size_);
            for (std::size_t at = section.begin; at + kLeaBytes <= end; at++) {
                if (image_[at] != kRex || image_[at + 1] != kLea || image_[at + 2] != kRdxRip ||
                    !nameAt(static_cast<std::int64_t>(at + kLeaBytes) + displacement(at + 3), key)) {
                    continue;
                }
                const std::optional<std::uint32_t> call = callAfter(at);
                if (call && found && *found != *call) {
                    return std::nullopt;  // the name goes to two different functions
                }
                found = call ? call : found;
            }
        }
        return found;
    }

    const unsigned char *image_;
    std::size_t size_;
    std::vector<Section> sections_;
};

}  // namespace gamedata
