// gamecam.cpp - the public API, the schedule (when to search), and the log.
#include "gamecam_internal.h"
#include <cinttypes>
#include <cstdarg>
#include <cstdio>

namespace gamecam {
namespace {

constexpr std::uint64_t kFirstScanFrames = 900;  // let the game settle into play first (10-15 s)
constexpr std::uint64_t kStableFrames = 300;     // after the camera changes kind, wait this long before searching
constexpr std::uint64_t kRetryFrames = 1800;     // no lock yet: search again this often
constexpr std::uint32_t kMaxMemoryScans = 20;
constexpr std::uint64_t kStackEveryFrames = 600;
constexpr std::uint32_t kMaxStackScans = 4;
constexpr std::uint64_t kSummaryEveryFrames = 1200;
constexpr std::uint32_t kMaxSummaries = 20;  // keeps the log short over a long session
constexpr std::size_t kLineChars = 512;

struct State {
    SRWLOCK lock = SRWLOCK_INIT;  // guards logger and latest, which other threads read
    void (*logger)(const char *) = nullptr;
    Observed latest{};
    // game thread only
    bool started = false;
    std::uint64_t firstFrame = 0;
    int lastMode = -1;
    bool lastInVehicle = false;
    std::uint64_t changedFrame = 0;
    bool changedSinceScan = true;
    std::uint64_t lastScanFrame = 0;
    std::uint32_t memoryScans = 0;
    std::uint32_t stackScans = 0;
    std::uint64_t lastStackFrame = 0;
    std::uint32_t summaries = 0;
    std::uint64_t lastFrame = ~std::uint64_t{0};
};

State &state() {
    static State instance;
    return instance;
}

void noteCameraKind(State &probe, const Observed &seen) {
    if (seen.cameraMode == probe.lastMode && seen.inVehicle == probe.lastInVehicle) {
        return;
    }
    probe.lastMode = seen.cameraMode;
    probe.lastInVehicle = seen.inVehicle;
    probe.changedFrame = seen.frame;
    probe.changedSinceScan = true;
    logLine("gamecam: camera mode %d, %s (frame %" PRIu64 ")", seen.cameraMode,
            seen.inVehicle ? "in a vehicle" : "on foot", seen.frame);
}

void maybeScanStack(State &probe, const Observed &seen) {
    if (probe.stackScans >= kMaxStackScans || seen.frame - probe.lastStackFrame < kStackEveryFrames) {
        return;
    }
    probe.stackScans++;
    probe.lastStackFrame = seen.frame;
    scanStack(seen);
}

// Searches until the probe has locked onto the camera: after the first seconds of play, when the camera changes kind,
// and now and then while nothing is locked.
void maybeStartMemoryScan(State &probe, const Observed &seen) {
    if (lockedCamera() != nullptr || probe.memoryScans >= kMaxMemoryScans ||
        seen.frame - probe.firstFrame < kFirstScanFrames || seen.frame - probe.changedFrame < kStableFrames) {
        return;
    }
    const bool due = probe.changedSinceScan || seen.frame - probe.lastScanFrame >= kRetryFrames;
    if (due && startMemoryScan(probe.memoryScans + 1)) {
        probe.memoryScans++;
        probe.changedSinceScan = false;
        probe.lastScanFrame = seen.frame;
    }
}

void logStart() {
    const ImageInfo image = gameImage();
    logLine("gamecam: on; game image 0x%" PRIxPTR ", size 0x%zx, link time 0x%08" PRIx32, image.base, image.size,
            image.timeStamp);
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

bool readCamera(const unsigned char *location, CameraStruct &out) {
    SIZE_T got = 0;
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
    if (!probe.started) {
        probe.started = true;
        probe.firstFrame = seen.frame;
        probe.lastStackFrame = seen.frame;
        logStart();
    }
    noteCameraKind(probe, seen);
    trackCandidates(seen);
    updateCulling(seen, eyes, vrActive);
    if (lockedCamera() == nullptr) {
        maybeScanStack(probe, seen);
    }
    maybeStartMemoryScan(probe, seen);
    if (seen.frame % kSummaryEveryFrames == 0 && probe.summaries < kMaxSummaries) {
        probe.summaries++;
        logTracking(seen);
    }
}

void beforeRender() {
    writeCulling();
}

}  // namespace gamecam
