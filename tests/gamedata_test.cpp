// gamedata_test.cpp - tests for src/gamedata/settings_reader.h on a small made-up image.
#include "test.h"
#include "gamedata/settings_reader.h"
#include <array>

namespace {
constexpr std::size_t kImageBytes = 0x400;
constexpr std::uint32_t kCodeBegin = 0x100;
constexpr std::uint32_t kCodeBytes = 0x100;
constexpr std::uint32_t kDataBegin = 0x300;
constexpr std::uint32_t kDataBytes = 0x100;
constexpr std::uint32_t kReader = 0x1F0;
constexpr std::uint32_t kOtherReader = 0x1E0;
constexpr std::size_t kLeaBytes = 7;
constexpr std::size_t kCallBytes = 5;
constexpr std::size_t kBetween = 4;  // another instruction between the lea and the call (mov r8, ...)
constexpr std::size_t kCallSpacing = 0x18;

using Image = std::array<unsigned char, kImageBytes>;

// A NUL-separated string table in the data section; returns where `name` starts.
std::uint32_t putName(Image &image, std::uint32_t &next, const char *name) {
    const std::uint32_t start = next;
    const std::size_t length = std::strlen(name);
    std::memcpy(image.data() + next, name, length);
    next += static_cast<std::uint32_t>(length) + 1;  // the NUL after it
    return start;
}

void putDisplacement(Image &image, std::size_t offset, std::int64_t displacement) {
    const auto value = static_cast<std::int32_t>(displacement);
    std::memcpy(image.data() + offset, &value, sizeof value);
}

// lea rdx, [name]; four bytes of another instruction; call reader
void putCall(Image &image, std::uint32_t offset, std::uint32_t name, std::uint32_t reader) {
    constexpr unsigned char kLea[3] = {0x48, 0x8D, 0x15};
    constexpr unsigned char kCallOpcode = 0xE8;
    std::memcpy(image.data() + offset, kLea, sizeof kLea);
    putDisplacement(image, offset + 3, static_cast<std::int64_t>(name) - static_cast<std::int64_t>(offset + kLeaBytes));
    const std::size_t call = offset + kLeaBytes + kBetween;
    image[call] = kCallOpcode;
    putDisplacement(image, call + 1, static_cast<std::int64_t>(reader) - static_cast<std::int64_t>(call + kCallBytes));
}

std::vector<gamedata::Section> sections() {
    return {gamedata::Section{kCodeBegin, kCodeBytes, true}, gamedata::Section{kDataBegin, kDataBytes, false}};
}

// Three names, each passed to the reader once; `last` gets a call to `lastReader`.
Image seatImage(std::uint32_t lastReader) {
    Image image{};
    std::uint32_t data = kDataBegin + 1;  // a NUL before the first name
    const std::uint32_t hertz = putName(image, data, "seat_hz");
    const std::uint32_t damping = putName(image, data, "seat_damping");
    const std::uint32_t travel = putName(image, data, "seat_travel");
    putCall(image, kCodeBegin, hertz, kReader);
    putCall(image, kCodeBegin + kCallSpacing, damping, kReader);
    putCall(image, kCodeBegin + 2 * kCallSpacing, travel, lastReader);
    return image;
}
}  // namespace

TEST(gamedata_finds_the_reader_all_names_go_to) {
    const Image image = seatImage(kReader);
    const gamedata::SettingsReaderSearch search(image.data(), image.size(), sections());
    const std::optional<std::uint32_t> reader = search.find({"seat_hz", "seat_damping", "seat_travel"});
    CHECK(reader.has_value());
    CHECK(reader.value_or(0) == kReader);
}

TEST(gamedata_names_that_disagree_find_nothing) {
    const Image image = seatImage(kOtherReader);
    const gamedata::SettingsReaderSearch search(image.data(), image.size(), sections());
    CHECK(!search.find({"seat_hz", "seat_damping", "seat_travel"}).has_value());
}

TEST(gamedata_a_name_must_be_a_whole_string) {
    const Image image = seatImage(kReader);
    const gamedata::SettingsReaderSearch search(image.data(), image.size(), sections());
    CHECK(!search.find({"travel"}).has_value());  // only the end of "seat_travel"
    CHECK(!search.find({"seat_speed"}).has_value());
}
