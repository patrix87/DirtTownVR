// hook_choice.h - which of the game functions on the camera upload's call chain takes the camera (pure, unit tested).
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace gamecam {

constexpr std::size_t kSlots = 8;         // game functions hooked at once while looking for the camera
constexpr std::size_t kArgRegisters = 4;  // rcx, rdx, r8, r9: the first four arguments of the Windows x64 convention

// What a hooked function was seen doing while it was inspected.
struct SlotStats {
    std::uint32_t calls = 0;                                // calls on the game thread
    std::array<std::uint32_t, kArgRegisters> matches = {};  // ... where this argument pointed at the game camera
};

struct Choice {
    bool found = false;
    std::size_t slot = 0;
    std::size_t argument = 0;
};

// The camera must be in the same argument on nearly every call: a function that only sometimes gets it does other work.
constexpr double kMinMatchRatio = 0.95;
// The scene renderer runs once a frame (twice when a preview camera renders too); the functions below it run for every
// pass and draw.
constexpr double kMaxCallsPerFrame = 4.0;

// The slots are in call-chain order, deepest first. The deepest function that takes the camera, often enough and seldom
// enough, is the renderer: swapping its camera argument changes what it culls and draws, and nothing the game keeps.
// The old mod hooked the same function (render(renderer, cmd, world, camera, time, extra): the camera in r9).
inline Choice chooseCameraFunction(const std::array<SlotStats, kSlots> &stats, std::size_t count,
                                   std::uint32_t frames) {
    Choice choice{};
    if (frames == 0) {
        return choice;
    }
    for (std::size_t slot = 0; slot < count && slot < kSlots; slot++) {
        const SlotStats &seen = stats[slot];
        const double perFrame = static_cast<double>(seen.calls) / static_cast<double>(frames);
        if (seen.calls == 0 || perFrame > kMaxCallsPerFrame) {
            continue;
        }
        for (std::size_t arg = kArgRegisters; arg-- > 0;) {  // r9 first: where the old mod found it
            if (static_cast<double>(seen.matches[arg]) >= kMinMatchRatio * static_cast<double>(seen.calls)) {
                choice.found = true;
                choice.slot = slot;
                choice.argument = arg;
                return choice;
            }
        }
    }
    return choice;
}

}  // namespace gamecam
