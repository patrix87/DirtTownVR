// gamecam_internal.h - what the files of src/gamecam share. Not used outside the module.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX  // std::min, not the windows.h macro
#include <windows.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include "camera_match.h"
#include "hook_choice.h"

namespace gamecam {

constexpr std::size_t kVectorBytes = 16;

// The argument registers at a hooked function's entry, as detour_thunks.asm saved them. A changed value is what the
// function receives.
struct Registers {
    std::uint64_t integer[kArgRegisters];               // rcx, rdx, r8, r9
    unsigned char vector[kArgRegisters][kVectorBytes];  // xmm0-xmm3
};

constexpr std::size_t kRegistersBytes = 96;  // the layout detour_thunks.asm uses
static_assert(sizeof(Registers) == kRegistersBytes, "detour_thunks.asm saves 96 bytes");

// A game function, as offsets in the game's executable.
struct GameFunction {
    std::uint32_t begin = 0;
    std::uint32_t size = 0;
};

using CallChain = std::array<GameFunction, kSlots>;

// The game's executable as loaded.
struct ImageInfo {
    std::uintptr_t base = 0;
    std::size_t size = 0;
    std::uint32_t timeStamp = 0;  // the PE header's link time: tells game builds apart in the log
};

// gamecam.cpp
void logLine(const char *format, ...);  // one line to the mod's log (any thread)
Observed latestObserved();              // the newest observed camera (any thread)
ImageInfo gameImage();
DWORD gameThread();                                         // the thread the camera blocks come from
bool readCamera(std::uint64_t address, CameraStruct &out);  // false when it cannot be read

// call_chain.cpp (game thread, inside the camera upload)
std::size_t gameCallChain(CallChain &out);  // the game functions on the current call chain, deepest first

// detours.cpp: MinHook, the slots, and what a hooked call does
bool inspect(const CallChain &chain, std::size_t count);  // hooks the functions; each call is checked for the camera
std::array<SlotStats, kSlots> inspectionStats();
void keepCameraHook(std::size_t slot, std::size_t argument);  // the other hooks go; this one swaps the camera
void removeHooks();

// camera_swap.cpp: the camera the renderer gets (game thread)
void swapCamera(Registers &registers, std::size_t argument);                 // from the kept hook, at every call
void updateSwap(const Observed &seen, const EyeViews &eyes, bool vrActive);  // at the first camera block of a frame
bool swapFailed();  // the swapped camera stopped reaching the renderer: the hook should go
void resetSwap();   // a new hook starts with no swaps and no failure

}  // namespace gamecam
