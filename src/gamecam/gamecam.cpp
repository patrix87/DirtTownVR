// gamecam.cpp - the probe's schedule: when to search, tracking what was found, and the log.
#include "gamecam_internal.h"
#include <cinttypes>
#include <cstdarg>
#include <cstdio>

namespace gamecam {
namespace {

constexpr std::uint64_t kFirstScanFrames = 900;  // let the game settle into play first (10-15 s)
constexpr std::uint64_t kStableFrames = 300;     // after the camera changes kind, wait this long before searching
constexpr std::uint32_t kMaxMemoryScans = 6;
constexpr std::uint64_t kStackEveryFrames = 600;
constexpr std::uint32_t kMaxStackScans = 8;
constexpr std::uint64_t kCheckEveryFrames = 2;  // a candidate check is one ReadProcessMemory per candidate
constexpr std::uint64_t kSummaryEveryFrames = 1200;
constexpr std::uint32_t kMaxSummaries = 20;  // keeps the log short over a long session
constexpr double kTrackToleranceM = 0.05;
constexpr float kTrackToleranceRad = 0.01f;  // 0.6 deg
constexpr std::size_t kMaxTracked = 16;
constexpr std::uint32_t kMinChecksToKeep = 50;
constexpr double kKeepHitRatio = 0.9;  // a candidate that followed the camera this often survives a new search
constexpr std::size_t kLineChars = 512;
constexpr double kPercent = 100.0;

struct State {
    SRWLOCK lock = SRWLOCK_INIT;  // guards logger and latest, which other threads read
    void (*logger)(const char *) = nullptr;
    Observed latest{};
    // game thread only
    std::array<Candidate, kMaxTracked> tracked{};
    std::size_t trackedCount = 0;
    bool started = false;
    std::uint64_t firstFrame = 0;
    int lastMode = -1;
    bool lastInVehicle = false;
    std::uint64_t changedFrame = 0;
    bool changedSinceScan = true;
    std::uint32_t memoryScans = 0;
    std::uint32_t stackScans = 0;
    std::uint64_t lastStackFrame = 0;
    std::uint32_t summaries = 0;
    std::uint64_t lastFrame = ~std::uint64_t{0};
    std::uint32_t blocksThisFrame = 0;
    std::uint32_t blocksLastFrame = 0;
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

bool worthKeeping(const Candidate &cand) {
    return cand.checks >= kMinChecksToKeep &&
           static_cast<double>(cand.positionHits) >= kKeepHitRatio * static_cast<double>(cand.checks);
}

bool tracked(const State &probe, const unsigned char *location) {
    for (std::size_t i = 0; i < probe.trackedCount; i++) {
        if (probe.tracked[i].location == location) {
            return true;
        }
    }
    return false;
}

// A finished search: the candidates that have followed the camera stay, the new ones fill the free places.
void mergeScanResults(State &probe) {
    Candidates fresh{};
    const std::size_t freshCount = takeScanResults(fresh);
    if (freshCount == 0) {
        return;
    }
    std::size_t kept = 0;
    for (std::size_t i = 0; i < probe.trackedCount; i++) {
        if (worthKeeping(probe.tracked[i])) {
            probe.tracked[kept] = probe.tracked[i];
            kept++;
        }
    }
    probe.trackedCount = kept;
    for (std::size_t i = 0; i < freshCount && probe.trackedCount < probe.tracked.size(); i++) {
        if (!tracked(probe, fresh[i].location)) {
            probe.tracked[probe.trackedCount] = fresh[i];
            probe.trackedCount++;
        }
    }
}

void checkTracked(State &probe, const Observed &seen) {
    for (std::size_t i = 0; i < probe.trackedCount; i++) {
        Candidate &cand = probe.tracked[i];
        CameraStruct cam{};
        SIZE_T got = 0;
        if (ReadProcessMemory(GetCurrentProcess(), cand.location, &cam, sizeof cam, &got) == FALSE ||
            got != sizeof cam) {
            continue;
        }
        cand.checks++;
        cand.positionHits += positionNear(cam, seen, kTrackToleranceM) ? 1U : 0U;
        cand.angleHits += anglesNear(cam, seen, kTrackToleranceRad) ? 1U : 0U;
        cand.last = cam;
    }
}

double percent(std::uint32_t hits, std::uint32_t checks) {
    return checks == 0 ? 0.0 : kPercent * static_cast<double>(hits) / static_cast<double>(checks);
}

void logSummary(State &probe, const Observed &seen) {
    if (probe.trackedCount == 0 || probe.summaries >= kMaxSummaries) {
        return;
    }
    probe.summaries++;
    logLine("gamecam: tracking %zu candidate(s) at frame %" PRIu64 " (game yaw %.4f pitch %.4f fovY %.2f, mode %d, "
            "%" PRIu32 " camera block(s) last frame)",
            probe.trackedCount, seen.frame, seen.yawRad, seen.pitchRad, seen.fovYDeg, seen.cameraMode,
            probe.blocksLastFrame);
    for (std::size_t i = 0; i < probe.trackedCount; i++) {
        const Candidate &cand = probe.tracked[i];
        logLine("gamecam:   0x%" PRIxPTR " %s: %" PRIu32 " checks, position %.0f%%, angles %.0f%%, now yaw %.4f "
                "pitch %.4f fov %.2f near %.3f far %.1f",
                reinterpret_cast<std::uintptr_t>(cand.location), cand.where, cand.checks,
                percent(cand.positionHits, cand.checks), percent(cand.angleHits, cand.checks), cand.last.yaw,
                cand.last.pitch, cand.last.fov, cand.last.nearZ, cand.last.farZ);
    }
}

void maybeScanStack(State &probe, const Observed &seen) {
    if (probe.stackScans >= kMaxStackScans || seen.frame - probe.lastStackFrame < kStackEveryFrames) {
        return;
    }
    probe.stackScans++;
    probe.lastStackFrame = seen.frame;
    scanStack(seen);
}

void maybeStartMemoryScan(State &probe, const Observed &seen) {
    const bool due = probe.changedSinceScan && seen.frame - probe.firstFrame >= kFirstScanFrames &&
                     seen.frame - probe.changedFrame >= kStableFrames;
    if (!due || probe.memoryScans >= kMaxMemoryScans) {
        return;
    }
    if (startMemoryScan(probe.memoryScans + 1)) {
        probe.memoryScans++;
        probe.changedSinceScan = false;
    }
}

void logStart() {
    const ImageInfo image = gameImage();
    logLine("gamecam: probe on (searches and logs only); game image 0x%" PRIxPTR ", size 0x%zx, link time 0x%08" PRIx32,
            image.base, image.size, image.timeStamp);
}

// The game can upload more than one camera block in a frame; only the first is followed, so the hit rates compare
// one camera with one camera.
bool firstBlockOfFrame(State &probe, std::uint64_t frame) {
    if (frame == probe.lastFrame) {
        probe.blocksThisFrame++;
        return false;
    }
    probe.blocksLastFrame = probe.blocksThisFrame;
    probe.blocksThisFrame = 1;
    probe.lastFrame = frame;
    return true;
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

void onCameraBlock(const Observed &seen) {
    State &probe = state();
    if (!firstBlockOfFrame(probe, seen.frame)) {
        return;
    }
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
    mergeScanResults(probe);
    if (seen.frame % kCheckEveryFrames == 0) {
        checkTracked(probe, seen);
    }
    maybeScanStack(probe, seen);
    maybeStartMemoryScan(probe, seen);
    if (seen.frame % kSummaryEveryFrames == 0) {
        logSummary(probe, seen);
    }
}

}  // namespace gamecam
