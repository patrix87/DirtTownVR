// tracking.cpp - following the candidates a search found, and locking onto the one that is the live game camera.
#include "gamecam_internal.h"
#include <cinttypes>

namespace gamecam {
namespace {

constexpr double kTrackToleranceM = 0.05;
constexpr float kTrackToleranceRad = 0.01f;  // 0.6 deg
constexpr float kTurningRad = 0.005f;        // the game camera turned this much since the last check
constexpr std::size_t kMaxTracked = 16;
constexpr std::uint32_t kMinChecksToKeep = 50;
constexpr double kKeepHitRatio = 0.9;  // a candidate that followed the camera this often survives a new search
// Locking: copies of a camera (the save's, the menu's) match while the camera stands still, so the live one must also
// have turned with it. The first probe run saw the live camera at 100 % over 2190 checks.
constexpr std::uint32_t kLockMinChecks = 120;
constexpr std::uint32_t kLockMinMoving = 20;
constexpr double kLockHitRatio = 0.99;
constexpr double kLockMovingRatio = 0.95;
constexpr std::uint32_t kLoseAfterMisses = 30;  // checks in a row where the locked camera did not match
constexpr double kPercent = 100.0;

struct Tracking {
    std::array<Candidate, kMaxTracked> tracked{};
    std::size_t count = 0;
    std::size_t locked = kMaxTracked;  // index into tracked, kMaxTracked when none
    float prevYaw = 0.0f;
    float prevPitch = 0.0f;
    bool havePrev = false;
};

Tracking &tracking() {
    static Tracking instance;
    return instance;
}

bool worthKeeping(const Candidate &cand) {
    return cand.checks >= kMinChecksToKeep &&
           static_cast<double>(cand.positionHits) >= kKeepHitRatio * static_cast<double>(cand.checks);
}

bool lockable(const Candidate &cand) {
    const auto ratio = [](std::uint32_t hits, std::uint32_t checks) {
        return static_cast<double>(hits) / static_cast<double>(checks);
    };
    return cand.checks >= kLockMinChecks && cand.movingChecks >= kLockMinMoving &&
           ratio(cand.positionHits, cand.checks) >= kLockHitRatio &&
           ratio(cand.angleHits, cand.checks) >= kLockHitRatio &&
           ratio(cand.movingHits, cand.movingChecks) >= kLockMovingRatio;
}

bool isTracked(const Tracking &state, const unsigned char *location) {
    for (std::size_t i = 0; i < state.count; i++) {
        if (state.tracked[i].location == location) {
            return true;
        }
    }
    return false;
}

// A finished search: the candidates that have followed the camera stay (the locked one first), the new ones fill the
// free places.
void mergeScanResults(Tracking &state) {
    Candidates fresh{};
    const std::size_t freshCount = takeScanResults(fresh);
    if (freshCount == 0) {
        return;
    }
    std::size_t kept = 0;
    for (std::size_t i = 0; i < state.count; i++) {
        if (i == state.locked || worthKeeping(state.tracked[i])) {
            if (i == state.locked) {
                state.locked = kept;
            }
            state.tracked[kept] = state.tracked[i];
            kept++;
        }
    }
    state.count = kept;
    for (std::size_t i = 0; i < freshCount && state.count < state.tracked.size(); i++) {
        if (!isTracked(state, fresh[i].location)) {
            state.tracked[state.count] = fresh[i];
            state.count++;
        }
    }
}

void checkOne(Candidate &cand, const Observed &seen, bool turning) {
    CameraStruct cam{};
    if (!readCamera(cand.location, cam)) {
        cand.missesInRow++;
        return;
    }
    const bool position = positionNear(cam, seen, kTrackToleranceM);
    const bool angles = anglesNear(cam, seen, kTrackToleranceRad);
    cand.checks++;
    cand.positionHits += position ? 1U : 0U;
    cand.angleHits += angles ? 1U : 0U;
    cand.movingChecks += turning ? 1U : 0U;
    cand.movingHits += (turning && position && angles) ? 1U : 0U;
    cand.missesInRow = position ? 0U : cand.missesInRow + 1U;
    cand.last = cam;
}

void chooseLock(Tracking &state) {
    if (state.locked < state.count) {
        return;
    }
    for (std::size_t i = 0; i < state.count; i++) {
        if (lockable(state.tracked[i])) {
            state.locked = i;
            const Candidate &cand = state.tracked[i];
            logLine("gamecam: locked onto the game camera at 0x%" PRIxPTR " %s (%" PRIu32 " checks, %" PRIu32
                    " while turning)",
                    reinterpret_cast<std::uintptr_t>(cand.location), cand.where, cand.checks, cand.movingChecks);
            return;
        }
    }
}

double percent(std::uint32_t hits, std::uint32_t checks) {
    return checks == 0 ? 0.0 : kPercent * static_cast<double>(hits) / static_cast<double>(checks);
}

}  // namespace

void trackCandidates(const Observed &seen) {
    Tracking &state = tracking();
    mergeScanResults(state);
    const bool turning = state.havePrev && (std::fabs(wrapRad(seen.yawRad - state.prevYaw)) > kTurningRad ||
                                            std::fabs(seen.pitchRad - state.prevPitch) > kTurningRad);
    state.prevYaw = seen.yawRad;
    state.prevPitch = seen.pitchRad;
    state.havePrev = true;
    for (std::size_t i = 0; i < state.count; i++) {
        checkOne(state.tracked[i], seen, turning);
    }
    if (state.locked < state.count && state.tracked[state.locked].missesInRow >= kLoseAfterMisses) {
        dropLock("it stopped following the camera");
    }
    chooseLock(state);
}

const unsigned char *lockedCamera() {
    const Tracking &state = tracking();
    return state.locked < state.count ? state.tracked[state.locked].location : nullptr;
}

void dropLock(const char *why) {
    Tracking &state = tracking();
    if (state.locked >= state.count) {
        return;
    }
    logLine("gamecam: lock on 0x%" PRIxPTR " dropped: %s",
            reinterpret_cast<std::uintptr_t>(state.tracked[state.locked].location), why);
    // Gone from the list too, so a new search can find the camera again (possibly at the same place).
    state.tracked[state.locked] = state.tracked[state.count - 1];
    state.count--;
    state.locked = kMaxTracked;
}

void logTracking(const Observed &seen) {
    const Tracking &state = tracking();
    if (state.count == 0) {
        return;
    }
    logLine("gamecam: tracking %zu candidate(s) at frame %" PRIu64 " (game yaw %.4f pitch %.4f fovY %.2f, mode %d)%s",
            state.count, seen.frame, seen.yawRad, seen.pitchRad, seen.fovYDeg, seen.cameraMode,
            state.locked < state.count ? "" : ", none locked");
    for (std::size_t i = 0; i < state.count; i++) {
        const Candidate &cand = state.tracked[i];
        logLine("gamecam:   %s0x%" PRIxPTR " %s: %" PRIu32 " checks, position %.0f%%, angles %.0f%%, turning %.0f%% of "
                "%" PRIu32 ", now yaw %.4f pitch %.4f fov %.2f",
                i == state.locked ? "LOCKED " : "", reinterpret_cast<std::uintptr_t>(cand.location), cand.where,
                cand.checks, percent(cand.positionHits, cand.checks), percent(cand.angleHits, cand.checks),
                percent(cand.movingHits, cand.movingChecks), cand.movingChecks, cand.last.yaw, cand.last.pitch,
                cand.last.fov);
    }
}

}  // namespace gamecam
