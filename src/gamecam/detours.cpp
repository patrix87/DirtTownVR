// detours.cpp - MinHook hooks on game functions, and what a hooked call does: count which argument points at the game
// camera (inspection), or give the renderer the mod's camera (the kept hook).
#include "gamecam_internal.h"
#include <MinHook.h>
#include <atomic>
#include <cinttypes>

extern "C" {
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): detour_thunks.asm jumps through this table
void *gamecam_trampolines[gamecam::kSlots] = {};
void gamecam_thunk_0();
void gamecam_thunk_1();
void gamecam_thunk_2();
void gamecam_thunk_3();
void gamecam_thunk_4();
void gamecam_thunk_5();
void gamecam_thunk_6();
void gamecam_thunk_7();
void gamecam_on_call(std::uint64_t slot, gamecam::Registers *registers);
}

namespace gamecam {
namespace {

using Thunk = void (*)();
constexpr std::array<Thunk, kSlots> kThunks = {gamecam_thunk_0, gamecam_thunk_1, gamecam_thunk_2, gamecam_thunk_3,
                                               gamecam_thunk_4, gamecam_thunk_5, gamecam_thunk_6, gamecam_thunk_7};
// The camera moves between the last camera block and the next call (a vehicle at 60 m/s: 1 m per game step).
constexpr double kInspectToleranceM = 1.0;
constexpr std::uint64_t kLowestPointer = 0x10000;
constexpr std::uint64_t kHighestPointer = 0x7FFFFFFFFFFF;  // the top of user-mode memory

enum class Mode : std::uint8_t {
    off,
    inspect,
    camera
};

struct Hook {
    void *target = nullptr;
    std::atomic<Mode> mode{Mode::off};
    std::size_t argument = 0;
    std::atomic<std::uint32_t> calls{0};
    std::array<std::atomic<std::uint32_t>, kArgRegisters> matches{};
};

struct Detours {
    bool initialised = false;
    std::array<Hook, kSlots> hooks;
};

Detours &detours() {
    static Detours instance;
    return instance;
}

bool pointerLike(std::uint64_t value) {
    return value >= kLowestPointer && value <= kHighestPointer && value % kStructAlign == 0;
}

void inspectCall(Hook &hook, const Registers &registers) {
    hook.calls++;
    const Observed seen = latestObserved();
    for (std::size_t arg = 0; arg < kArgRegisters; arg++) {
        CameraStruct cam{};
        if (pointerLike(registers.integer[arg]) && readCamera(registers.integer[arg], cam) && plausible(cam) &&
            positionNear(cam, seen, kInspectToleranceM)) {
            hook.matches[arg]++;
        }
    }
}

bool initialise(Detours &state) {
    if (state.initialised) {
        return true;
    }
    const MH_STATUS status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
        logLine("gamecam: MinHook did not start: %s", MH_StatusToString(status));
        return false;
    }
    state.initialised = true;
    return true;
}

void removeHook(Hook &hook) {
    if (hook.target == nullptr) {
        return;
    }
    hook.mode = Mode::off;
    const MH_STATUS status = MH_RemoveHook(hook.target);  // disables it first
    if (status != MH_OK) {
        logLine("gamecam: hook on %p not removed: %s", hook.target, MH_StatusToString(status));
    }
    hook.target = nullptr;
}

}  // namespace

bool inspect(const CallChain &chain, std::size_t count) {
    Detours &state = detours();
    if (!initialise(state)) {
        return false;
    }
    auto *base = reinterpret_cast<unsigned char *>(GetModuleHandleW(nullptr));
    std::size_t hooked = 0;
    for (std::size_t slot = 0; slot < count && slot < kSlots; slot++) {
        Hook &hook = state.hooks[slot];
        void *target = base + chain[slot].begin;
        hook.calls = 0;
        for (std::atomic<std::uint32_t> &matches : hook.matches) {
            matches = 0;
        }
        const MH_STATUS created =
            MH_CreateHook(target, reinterpret_cast<void *>(kThunks[slot]), &gamecam_trampolines[slot]);
        if (created != MH_OK) {
            logLine("gamecam: no hook on game+0x%" PRIx32 ": %s", chain[slot].begin, MH_StatusToString(created));
            continue;
        }
        hook.target = target;
        hook.mode = Mode::inspect;
        if (MH_QueueEnableHook(target) == MH_OK) {
            hooked++;
        }
    }
    const MH_STATUS applied = MH_ApplyQueued();
    if (applied != MH_OK) {
        logLine("gamecam: hooks not enabled: %s", MH_StatusToString(applied));
        removeHooks();
        return false;
    }
    return hooked != 0;
}

std::array<SlotStats, kSlots> inspectionStats() {
    std::array<SlotStats, kSlots> stats{};
    const Detours &state = detours();
    for (std::size_t slot = 0; slot < kSlots; slot++) {
        stats[slot].calls = state.hooks[slot].calls;
        for (std::size_t arg = 0; arg < kArgRegisters; arg++) {
            stats[slot].matches[arg] = state.hooks[slot].matches[arg];
        }
    }
    return stats;
}

void keepCameraHook(std::size_t slot, std::size_t argument) {
    Detours &state = detours();
    for (std::size_t other = 0; other < kSlots; other++) {
        if (other != slot) {
            removeHook(state.hooks[other]);
        }
    }
    Hook &hook = state.hooks[slot];
    hook.argument = argument;
    hook.mode = Mode::camera;
}

void removeHooks() {
    for (Hook &hook : detours().hooks) {
        removeHook(hook);
    }
}

}  // namespace gamecam

// From detour_thunks.asm, at every call of a hooked function, before it runs. Only the game thread's calls are looked
// at: the camera and the mod's state belong to it.
extern "C" void gamecam_on_call(std::uint64_t slot, gamecam::Registers *registers) {
    if (slot >= gamecam::kSlots || registers == nullptr || GetCurrentThreadId() != gamecam::gameThread()) {
        return;
    }
    gamecam::Hook &hook = gamecam::detours().hooks[slot];
    switch (hook.mode.load()) {
        case gamecam::Mode::inspect:
            gamecam::inspectCall(hook, *registers);
            break;
        case gamecam::Mode::camera:
            gamecam::swapCamera(*registers, hook.argument);
            break;
        case gamecam::Mode::off:
        default:
            break;
    }
}
