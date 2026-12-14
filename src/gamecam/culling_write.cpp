// culling_write.cpp - widening the game camera's field of view so the game culls for the whole headset view.
// The game culls with its own camera: 55 deg vertical on foot and 80 in the cockpit, against 109 per eye on a Valve
// Index, so the edges of the view went missing. The mod rebuilds the projection from the headset anyway, so a wider
// game FOV only changes what the game draws.
#include "gamecam_internal.h"
#include <cinttypes>
#include <cstddef>
#include "culling.h"

namespace gamecam {
namespace {

// The struct must still look like this frame's camera before anything is written into it: the stack slot it lives in
// could hold something else at another moment of the frame.
constexpr double kWriteToleranceM = 3.0;    // a vehicle at 60 m/s moves 1 m per game step
constexpr float kWriteToleranceRad = 0.6f;  // a fast mouse flick between two frames
constexpr float kFovMatchDeg = 0.5f;        // the projection round-trip (1 / tan) keeps it within a hundredth
constexpr float kSameFovDeg = 0.01f;
constexpr std::uint32_t kJudgeAfterBlocks = 300;  // decide whether the write reaches the game after this many frames
constexpr double kMinEffectiveRatio = 0.5;
constexpr std::uint32_t kLoseAfterRefusals = 60;
constexpr std::uint64_t kSummaryEveryFrames = 1800;
constexpr std::uint32_t kMaxSummaries = 15;
constexpr double kPercent = 100.0;

struct CullingState {
    DWORD gameThread = 0;
    bool enabled = false;
    bool givenUp = false;
    float targetDeg = 0.0f;
    float gameDeg = 0.0f;  // the game's own FOV, read before the first write of a frame
    float writtenDeg = 0.0f;
    bool wroteSinceBlock = false;
    bool firstWriteOfFrame = true;
    bool restorePending = false;
    const unsigned char *location = nullptr;
    std::uint32_t writes = 0;
    std::uint32_t refusals = 0;
    std::uint32_t refusalsInRow = 0;
    std::uint32_t resets = 0;  // frames where the game had put its own FOV back: it rebuilds the struct every frame
    std::uint32_t keeps = 0;   // frames where it still held the written FOV
    std::uint32_t judged = 0;  // camera blocks after a write
    std::uint32_t effective = 0;
    std::uint32_t summaries = 0;
};

CullingState &culling() {
    static CullingState instance;
    return instance;
}

bool stillTheCamera(const CameraStruct &cam, const Observed &seen) {
    return plausible(cam) && positionNear(cam, seen, kWriteToleranceM) &&
           std::fabs(wrapRad(cam.yaw - seen.yawRad)) <= kWriteToleranceRad &&
           std::fabs(cam.pitch - seen.pitchRad) <= kWriteToleranceRad;
}

bool writeFov(const unsigned char *location, float fovDeg) {
    SIZE_T done = 0;
    return WriteProcessMemory(GetCurrentProcess(), const_cast<unsigned char *>(location) + offsetof(CameraStruct, fov),
                              &fovDeg, sizeof fovDeg, &done) != FALSE &&
           done == sizeof fovDeg;
}

double percent(std::uint32_t part, std::uint32_t whole) {
    return whole == 0 ? 0.0 : kPercent * static_cast<double>(part) / static_cast<double>(whole);
}

// Did the last write reach the camera the game rendered with? The camera block shows the game's projection.
void judgeLastWrite(CullingState &state, const Observed &seen) {
    if (!state.wroteSinceBlock) {
        return;
    }
    state.wroteSinceBlock = false;
    state.judged++;
    state.effective += std::fabs(seen.fovYDeg - state.writtenDeg) <= kFovMatchDeg ? 1U : 0U;
    if (state.judged == kJudgeAfterBlocks &&
        static_cast<double>(state.effective) < kMinEffectiveRatio * static_cast<double>(state.judged)) {
        state.givenUp = true;
        state.restorePending = true;
        logLine("gamecam: culling FOV off: the game rendered with it in only %" PRIu32 " of %" PRIu32
                " frames (the write comes after the game has used its camera)",
                state.effective, state.judged);
    }
}

void logCulling(CullingState &state, const Observed &seen) {
    if (seen.frame % kSummaryEveryFrames != 0 || state.summaries >= kMaxSummaries || state.writes == 0) {
        return;
    }
    state.summaries++;
    logLine("gamecam: culling FOV %.1f deg (game's own %.1f, rendered %.1f, mode %d): %" PRIu32 " writes, in effect "
            "%.0f%% of %" PRIu32 " frames, game rebuilt its camera %.0f%% of frames, %" PRIu32 " refused",
            state.targetDeg, state.gameDeg, seen.fovYDeg, seen.cameraMode, state.writes,
            percent(state.effective, state.judged), state.judged, percent(state.resets, state.resets + state.keeps),
            state.refusals);
}

// The struct as it is now, if it is still this frame's camera; counts a refusal otherwise.
bool currentCamera(CullingState &state, CameraStruct &cam) {
    if (readCamera(state.location, cam) && stillTheCamera(cam, latestObserved())) {
        state.refusalsInRow = 0;
        return true;
    }
    state.refusals++;
    state.refusalsInRow++;
    if (state.refusalsInRow >= kLoseAfterRefusals) {
        state.refusalsInRow = 0;
        state.enabled = false;
        dropLock("it no longer looks like the camera when the frame starts");
    }
    return false;
}

// The game's own FOV comes back when the game rebuilds its camera, or is put back here when the mod stops writing.
void restoreGameFov(CullingState &state) {
    state.restorePending = false;
    CameraStruct cam{};
    if (state.location != nullptr && state.gameDeg > 0.0f && readCamera(state.location, cam) &&
        stillTheCamera(cam, latestObserved()) && std::fabs(cam.fov - state.writtenDeg) <= kSameFovDeg) {
        writeFov(state.location, state.gameDeg);
    }
}

}  // namespace

void updateCulling(const Observed &seen, const EyeViews &eyes, bool vrActive) {
    CullingState &state = culling();
    state.gameThread = GetCurrentThreadId();
    judgeLastWrite(state, seen);
    state.firstWriteOfFrame = true;
    const unsigned char *location = lockedCamera();
    const bool enable = vrActive && eyes.valid && !state.givenUp && location != nullptr;
    if (!enable && state.enabled) {
        state.restorePending = true;
    }
    state.enabled = enable;
    if (enable) {
        state.location = location;
        state.targetDeg = cullingFovDeg(seen.view, eyes, seen.aspect);
    }
    logCulling(state, seen);
}

void writeCulling() {
    CullingState &state = culling();
    if (GetCurrentThreadId() != state.gameThread) {
        return;
    }
    if (state.restorePending) {
        restoreGameFov(state);
    }
    CameraStruct cam{};
    if (!state.enabled || !currentCamera(state, cam)) {
        return;
    }
    if (state.firstWriteOfFrame) {
        state.firstWriteOfFrame = false;
        const bool rebuilt = state.writes == 0 || std::fabs(cam.fov - state.writtenDeg) > kSameFovDeg;
        if (rebuilt) {
            state.gameDeg = cam.fov;
        }
        state.resets += (rebuilt && state.writes != 0) ? 1U : 0U;
        state.keeps += rebuilt ? 0U : 1U;
    }
    const float fov = std::max(state.targetDeg, state.gameDeg);
    if (std::fabs(cam.fov - fov) <= kSameFovDeg) {
        state.wroteSinceBlock = state.writes != 0;  // already in place: judged like a write
        return;
    }
    if (writeFov(state.location, fov)) {
        state.writes++;
        state.writtenDeg = fov;
        state.wroteSinceBlock = true;
    }
}

}  // namespace gamecam
