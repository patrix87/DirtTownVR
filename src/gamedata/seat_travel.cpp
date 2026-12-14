// seat_travel.cpp - the game's machine data reader, hooked so every driver seat has no travel.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <MinHook.h>
#include <atomic>
#include <cinttypes>
#include <cstdarg>
#include <cstdio>
#include "gamedata.h"
#include "settings_reader.h"

namespace gamedata {
namespace {

// Every machine's data table is read through this function: value = reader(table, name, fallback). Signature from the
// dirttown-vr-mod project; the function is found by the names below, which only it is called with.
using TableReader = float (*)(void *, const char *, float);

constexpr const char *kSeatTravel = "seat_travel";
constexpr std::uint32_t kMaxSeatLogs = 20;  // one per machine type, plus reloads
constexpr std::size_t kLineChars = 512;

struct State {
    std::atomic<void (*)(const char *)> logger{nullptr};
    TableReader original = nullptr;
    std::atomic<std::uint32_t> seatLogs{0};
};

State &state() {
    static State instance;
    return instance;
}

void logLine(const char *format, ...) {
    char line[kLineChars] = {};
    va_list args = nullptr;
    va_start(args, format);
    const int written = std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    void (*const sink)(const char *) = state().logger;
    if (written >= 0 && sink != nullptr) {
        sink(line);
    }
}

// The game thread (or its loader threads), for every value of every machine: only seat_travel changes.
float readTable(void *table, const char *name, float fallback) {
    State &hook = state();
    if (hook.original == nullptr) {
        return fallback;  // not reached: the hook is enabled only after the original is set
    }
    const float value = hook.original(table, name, fallback);
    if (name == nullptr || std::strcmp(name, kSeatTravel) != 0) {
        return value;
    }
    if (hook.seatLogs++ < kMaxSeatLogs) {
        logLine("game data: seat_travel %.3f -> 0 (the cockpit view stays fixed to the cab)", value);
    }
    return 0.0f;
}

// The sections of the game's executable as loaded.
std::vector<Section> imageSections(const unsigned char *image) {
    IMAGE_DOS_HEADER dos{};
    std::memcpy(&dos, image, sizeof dos);
    IMAGE_NT_HEADERS64 headers{};
    std::memcpy(&headers, image + dos.e_lfanew, sizeof headers);
    const std::size_t first = static_cast<std::size_t>(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                              headers.FileHeader.SizeOfOptionalHeader;
    std::vector<Section> sections;
    for (WORD i = 0; i < headers.FileHeader.NumberOfSections; i++) {
        IMAGE_SECTION_HEADER header{};
        std::memcpy(&header, image + first + i * sizeof header, sizeof header);
        sections.push_back(Section{header.VirtualAddress, header.Misc.VirtualSize,
                                   (header.Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0});
    }
    return sections;
}

std::size_t imageSize(const unsigned char *image) {
    IMAGE_DOS_HEADER dos{};
    std::memcpy(&dos, image, sizeof dos);
    IMAGE_NT_HEADERS64 headers{};
    std::memcpy(&headers, image + dos.e_lfanew, sizeof headers);
    return headers.OptionalHeader.SizeOfImage;
}

bool hookReader(unsigned char *target) {
    const MH_STATUS initialised = MH_Initialize();
    if (initialised != MH_OK && initialised != MH_ERROR_ALREADY_INITIALIZED) {
        logLine("game data: MinHook did not start: %s", MH_StatusToString(initialised));
        return false;
    }
    void *original = nullptr;
    MH_STATUS status = MH_CreateHook(target, reinterpret_cast<void *>(&readTable), &original);
    if (status == MH_OK) {
        state().original = reinterpret_cast<TableReader>(original);
        status = MH_EnableHook(target);
    }
    if (status != MH_OK) {
        logLine("game data: machine data reader not hooked: %s", MH_StatusToString(status));
        return false;
    }
    return true;
}

}  // namespace

void setLogger(void (*sink)(const char *)) {
    state().logger = sink;
}

void holdSeatsStill() {
    auto *image = reinterpret_cast<unsigned char *>(GetModuleHandleW(nullptr));
    if (image == nullptr) {
        return;
    }
    const SettingsReaderSearch search(image, imageSize(image), imageSections(image));
    const std::optional<std::uint32_t> reader = search.find({"seat_hz", "seat_damping", kSeatTravel});
    if (!reader) {
        logLine("game data: machine data reader not found (a game update?); the driver seat keeps its travel");
        return;
    }
    if (hookReader(image + *reader)) {
        logLine("game data: machine data reader at game+0x%" PRIx32 " hooked: driver seats have no travel", *reader);
    }
}

}  // namespace gamedata
