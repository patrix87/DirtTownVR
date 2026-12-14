// gamecam.cpp - the public API, the steps from looking for the renderer to swapping its camera, and the log.
#include "gamecam_internal.h"
#include <atomic>
#include <cinttypes>
#include <cstdarg>
#include <cstdio>

namespace gamecam {
namespace {

constexpr std::uint32_t kSettleFrames = 300;   // headset frames of play before looking (the game has settled)
constexpr std::uint64_t kInspectFrames = 120;  // frames the candidate functions are watched
constexpr std::uint32_t kMaxAttempts = 3;      // another try in another camera kind, then the head coupling stays
constexpr std::size_t kLineChars = 512;
constexpr float kRotationMatch = 0.01f;  // the game's rotation against viewFromAngles of its yaw and pitch
constexpr double kPercent = 100.0;

enum class Phase : std::uint8_t {
    waiting,
    inspecting,
    swapping,
    off
};

struct State {
    SRWLOCK lock = SRWLOCK_INIT;  // guards logger and latest, which other threads read
    void (*logger)(const char *) = nullptr;
    Observed latest{};
    std::atomic<DWORD> gameThread{0};
    // game thread only
    Phase phase = Phase::waiting;
    bool started = false;
    std::uint64_t lastFrame = ~std::uint64_t{0};
    int lastMode = -1;
    bool lastInVehicle = false;
    std::uint32_t settled = 0;
    std::uint32_t attempts = 0;
    CallChain chain{};
    std::size_t chainCount = 0;
    std::uint64_t inspectStart = 0;
    std::uint32_t rotationChecks = 0;
    std::uint32_t rotationMatches = 0;
};

State &state() {
    static State instance;
    return instance;
}

void logStart() {
    const ImageInfo image = gameImage();
    logLine("gamecam: on; game image 0x%" PRIxPTR ", size 0x%zx, link time 0x%08" PRIx32, image.base, image.size,
            image.timeStamp);
}

// A new camera kind is another chance for a search that found nothing.
void noteCameraKind(State &probe, const Observed &seen) {
    if (seen.cameraMode == probe.lastMode && seen.inVehicle == probe.lastInVehicle) {
        return;
    }
    probe.lastMode = seen.cameraMode;
    probe.lastInVehicle = seen.inVehicle;
    logLine("gamecam: camera mode %d, %s (frame %" PRIu64 ")", seen.cameraMode,
            seen.inVehicle ? "in a vehicle" : "on foot", seen.frame);
    if (probe.phase == Phase::off && probe.attempts < kMaxAttempts) {
        probe.phase = Phase::waiting;
        probe.settled = 0;
    }
}

void giveUp(State &probe, const char *why) {
    removeHooks();
    probe.phase = Phase::off;
    logLine("gamecam: %s; the head-coupled camera stays in use", why);
}

// Inside the camera upload: the game functions above it are the candidates for the renderer.
void startInspection(State &probe, const Observed &seen) {
    probe.attempts++;
    logLine("gamecam: looking for the renderer (attempt %" PRIu32 ", camera mode %d)", probe.attempts, seen.cameraMode);
    probe.chainCount = gameCallChain(probe.chain);
    if (probe.chainCount == 0 || !inspect(probe.chain, probe.chainCount)) {
        giveUp(probe, "no game function could be hooked");
        return;
    }
    probe.phase = Phase::inspecting;
    probe.inspectStart = seen.frame;
    probe.rotationChecks = 0;
    probe.rotationMatches = 0;
}

void checkRotation(State &probe, const Observed &seen) {
    float rebuilt[kMatrixFloats] = {};
    viewFromAngles(seen.yawRad, seen.pitchRad, rebuilt);
    probe.rotationChecks++;
    probe.rotationMatches += rotationDifference(rebuilt, seen.view) <= kRotationMatch ? 1U : 0U;
}

void finishInspection(State &probe, const Observed &seen) {
    const auto frames = static_cast<std::uint32_t>(seen.frame - probe.inspectStart);
    const std::array<SlotStats, kSlots> stats = inspectionStats();
    for (std::size_t slot = 0; slot < probe.chainCount; slot++) {
        logLine("gamecam:   game+0x%" PRIx32 ": %.1f calls per frame, camera in rcx %" PRIu32 " rdx %" PRIu32
                " r8 %" PRIu32 " r9 %" PRIu32 " times",
                probe.chain[slot].begin, static_cast<double>(stats[slot].calls) / static_cast<double>(frames),
                stats[slot].matches[0], stats[slot].matches[1], stats[slot].matches[2], stats[slot].matches[3]);
    }
    logLine("gamecam:   the game's rotation was its yaw and pitch in %.0f%% of %" PRIu32 " frames",
            kPercent * static_cast<double>(probe.rotationMatches) / static_cast<double>(probe.rotationChecks),
            probe.rotationChecks);
    const Choice choice = chooseCameraFunction(stats, probe.chainCount, frames);
    if (!choice.found) {
        giveUp(probe, "no function on the call chain takes the camera");
        return;
    }
    resetSwap();
    keepCameraHook(choice.slot, choice.argument);
    probe.phase = Phase::swapping;
    logLine("gamecam: camera hook on game+0x%" PRIx32 " (argument %zu): the renderer gets the headset's camera",
            probe.chain[choice.slot].begin, choice.argument + 1);
}

void step(State &probe, const Observed &seen, const EyeViews &eyes, bool vrActive) {
    switch (probe.phase) {
        case Phase::waiting:
            probe.settled += vrActive ? 1U : 0U;
            if (probe.settled >= kSettleFrames) {
                startInspection(probe, seen);
            }
            break;
        case Phase::inspecting:
            checkRotation(probe, seen);
            if (seen.frame - probe.inspectStart >= kInspectFrames) {
                finishInspection(probe, seen);
            }
            break;
        case Phase::swapping:
            updateSwap(seen, eyes, vrActive);
            if (swapFailed()) {
                giveUp(probe, "camera hook off");  // another camera kind tries again, within kMaxAttempts
            }
            break;
        case Phase::off:
        default:
            break;
    }
}

}  // namespace

void setLogger(void (*sink)(const char *)) {
    State &probe = state();
    AcquireSRWLockExclusive(&probe.lock);
    probe.logger = sink;
    ReleaseSRWLockExclusive(&probe.lock);
}

void logLine(const char *format, ...) {
    char line[kLineChars] = {};
    va_list args = nullptr;
    va_start(args, format);
    const int written = std::vsnprintf(line, sizeof line, format, args);
    va_end(args);
    if (written < 0) {
        return;
    }
    State &probe = state();
    AcquireSRWLockShared(&probe.lock);
    void (*const sink)(const char *) = probe.logger;
    ReleaseSRWLockShared(&probe.lock);
    if (sink != nullptr) {
        sink(line);
    }
}

Observed latestObserved() {
    State &probe = state();
    AcquireSRWLockShared(&probe.lock);
    const Observed copy = probe.latest;
    ReleaseSRWLockShared(&probe.lock);
    return copy;
}

DWORD gameThread() {
    return state().gameThread;
}

bool readCamera(std::uint64_t address, CameraStruct &out) {
    SIZE_T got = 0;
    const void *location = nullptr;
    std::memcpy(static_cast<void *>(&location), &address, sizeof location);
    return location != nullptr && ReadProcessMemory(GetCurrentProcess(), location, &out, sizeof out, &got) != FALSE &&
           got == sizeof out;
}

ImageInfo gameImage() {
    ImageInfo image{};
    const HMODULE module = GetModuleHandleW(nullptr);
    if (module == nullptr) {
        return image;
    }
    const auto *bytes = reinterpret_cast<const unsigned char *>(module);
    IMAGE_DOS_HEADER dos{};
    std::memcpy(&dos, bytes, sizeof dos);
    IMAGE_NT_HEADERS64 headers{};
    std::memcpy(&headers, bytes + dos.e_lfanew, sizeof headers);
    image.base = reinterpret_cast<std::uintptr_t>(module);
    image.size = headers.OptionalHeader.SizeOfImage;
    image.timeStamp = headers.FileHeader.TimeDateStamp;
    return image;
}

void onCameraBlock(const Observed &seen, const EyeViews &eyes, bool vrActive) {
    State &probe = state();
    // The game can upload more than one camera block in a frame; the first is the scene camera.
    if (seen.frame == probe.lastFrame) {
        return;
    }
    probe.lastFrame = seen.frame;
    AcquireSRWLockExclusive(&probe.lock);
    probe.latest = seen;
    ReleaseSRWLockExclusive(&probe.lock);
    probe.gameThread = GetCurrentThreadId();
    if (!probe.started) {
        probe.started = true;
        logStart();
    }
    noteCameraKind(probe, seen);
    step(probe, seen, eyes, vrActive);
}

}  // namespace gamecam
