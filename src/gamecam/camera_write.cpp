// camera_write.cpp - what the mod writes into the game's camera: a culling FOV wide enough for the headset, and, once
// that has proved to reach the game, the direction of the headset view.
// The game culls with its own camera: 55 deg vertical on foot and 80 in the cockpit, against 109 per eye on a Valve
// Index, so the edges of the view went missing; and it pointed where the injected mouse movement had turned it, so the
// world went missing wherever the mouse, the stick or the coupling's lag put it elsewhere. The mod rebuilds the view
// and projection from the headset, so what it writes only changes what the game draws. The game's own direction, read
// just before the write, stays the base the mod builds the view on (gameRotation).
#include "gamecam_internal.h"
#include <cinttypes>
#include <cstddef>
#include "culling.h"

namespace gamecam {
namespace {

// The struct must still look like the camera before anything is written into it: the stack slot it lives in could
// hold something else at another moment of the frame.
constexpr double kWriteToleranceM = 3.0;    // a vehicle at 60 m/s moves 1 m per game step
constexpr float kWriteToleranceRad = 0.6f;  // a fast mouse flick between two frames
constexpr float kFovMatchDeg = 0.5f;        // the projection round-trip (1 / tan) keeps it within a hundredth
constexpr float kAngleMatchRad = 0.002f;    // the view rotation round-trip keeps it within 1e-5
constexpr float kRotationMatch = 0.01f;     // the game's rotation against viewFromAngles of its yaw and pitch
constexpr float kSameValue = 1e-6f;
constexpr float kMaxPitchRad = 1.55f;         // just short of straight up or down, where the game's yaw is undefined
constexpr std::uint32_t kWindowBlocks = 300;  // the writes are judged over windows of this many frames
constexpr double kMinEffectiveRatio = 0.5;    // below this the writes come too late: stop
constexpr double kDirectRatio = 0.9;  // what a window of FOV writes, rebuilds and rotation checks must reach first
constexpr std::uint32_t kLoseAfterRefusals = 60;
constexpr std::uint64_t kSummaryEveryFrames = 1800;
constexpr std::uint32_t kMaxSummaries = 15;
constexpr double kPercent = 100.0;
constexpr std::size_t kYawOffset = offsetof(CameraStruct, yaw);
constexpr std::size_t kFovOffset = offsetof(CameraStruct, fov);

struct Angles {
    float yaw = 0.0f;
    float pitch = 0.0f;
};

// Counts over one window of frames.
struct Window {
    std::uint32_t judged = 0;  // camera blocks after a write
    std::uint32_t effective = 0;
    std::uint32_t rebuilds = 0;  // frames where the game had rebuilt its camera (its own values were back)
    std::uint32_t keeps = 0;     // frames where it still held the written values
    std::uint32_t rotationChecks = 0;
    std::uint32_t rotationMatches = 0;
    bool direct = false;  // direct control was on for (part of) the window
};

struct WriteState {
    DWORD gameThread = 0;
    bool enabled = false;
    bool direct = false;  // the direction is written too
    bool givenUp = false;
    const unsigned char *location = nullptr;
    float targetFov = 0.0f;
    Angles target;    // the headset view, for direct control
    Angles expected;  // what the game's own direction should be close to (the last block, or the last base)
    Angles base;      // the game's own direction this frame
    bool haveBase = false;
    float gameFov = 0.0f;  // the game's own FOV
    float writtenFov = 0.0f;
    Angles written;
    bool wroteDirection = false;  // the last write included the direction
    bool wroteSinceBlock = false;
    bool firstWriteOfFrame = true;
    bool restorePending = false;
    std::uint32_t writes = 0;
    std::uint32_t refusals = 0;
    std::uint32_t refusalsInRow = 0;
    Window window;      // the frames being counted
    Window lastWindow;  // the last complete window
    std::uint32_t windows = 0;
    bool directFailed = false;  // direct control stopped reaching the game once: not tried again
    std::uint32_t summaries = 0;
};

WriteState &writes() {
    static WriteState instance;
    return instance;
}

double ratio(std::uint32_t part, std::uint32_t whole) {
    return whole == 0 ? 0.0 : static_cast<double>(part) / static_cast<double>(whole);
}

bool same(float first, float second) {
    return std::fabs(first - second) <= kSameValue;
}

// Holds exactly what the mod wrote last: the game has not rebuilt its camera since.
bool holdsOurValues(const WriteState &state, const CameraStruct &cam) {
    return state.writes != 0 && same(cam.fov, state.writtenFov) &&
           (!state.wroteDirection || (same(cam.yaw, state.written.yaw) && same(cam.pitch, state.written.pitch)));
}

bool looksLikeCamera(const CameraStruct &cam, const Angles &angles, const Observed &seen) {
    return plausible(cam) && positionNear(cam, seen, kWriteToleranceM) &&
           std::fabs(wrapRad(cam.yaw - angles.yaw)) <= kWriteToleranceRad &&
           std::fabs(cam.pitch - angles.pitch) <= kWriteToleranceRad;
}

void refuse(WriteState &state) {
    state.refusals++;
    state.refusalsInRow++;
    if (state.refusalsInRow >= kLoseAfterRefusals) {
        state.refusalsInRow = 0;
        state.enabled = false;
        state.direct = false;
        dropLock("it no longer looks like the camera when the frame starts");
    }
}

// The game's own values, read before the first write of a frame: its FOV, and its direction (the base of the view).
void noteGameValues(WriteState &state, const CameraStruct &cam) {
    state.firstWriteOfFrame = false;
    state.gameFov = cam.fov;
    state.base = Angles{cam.yaw, cam.pitch};
    state.haveBase = true;
    state.window.rebuilds += state.writes != 0 ? 1U : 0U;
}

bool write(const unsigned char *location, std::size_t offset, const void *values, std::size_t bytes) {
    SIZE_T done = 0;
    return WriteProcessMemory(GetCurrentProcess(), const_cast<unsigned char *>(location) + offset, values, bytes,
                              &done) != FALSE &&
           done == bytes;
}

void writeValues(WriteState &state, const CameraStruct &cam) {
    const float fov = std::max(state.targetFov, state.gameFov);
    if (state.direct) {
        const float values[3] = {state.target.yaw, state.target.pitch, fov};  // yaw, pitch and fov are contiguous
        if (!(same(cam.yaw, values[0]) && same(cam.pitch, values[1]) && same(cam.fov, fov)) &&
            !write(state.location, kYawOffset, values, sizeof values)) {
            return;
        }
        state.written = state.target;
    } else if (!same(cam.fov, fov) && !write(state.location, kFovOffset, &fov, sizeof fov)) {
        return;
    }
    state.writes++;
    state.writtenFov = fov;
    state.wroteDirection = state.direct;
    state.wroteSinceBlock = true;
}

// Did the last write reach the camera the game rendered with? The camera block shows the game's projection and view.
void judgeLastWrite(WriteState &state, const Observed &seen) {
    if (!state.wroteSinceBlock) {
        return;
    }
    state.wroteSinceBlock = false;
    const bool fov = std::fabs(seen.fovYDeg - state.writtenFov) <= kFovMatchDeg;
    const bool direction =
        !state.wroteDirection || (std::fabs(wrapRad(seen.yawRad - state.written.yaw)) <= kAngleMatchRad &&
                                  std::fabs(seen.pitchRad - state.written.pitch) <= kAngleMatchRad);
    state.window.judged++;
    state.window.effective += (fov && direction) ? 1U : 0U;
    state.window.direct = state.window.direct || state.wroteDirection;
}

// A complete window: stop writing when the writes mostly missed, leave direct control when it did not keep up.
void closeWindow(WriteState &state) {
    if (state.window.judged < kWindowBlocks) {
        return;
    }
    state.lastWindow = state.window;
    state.window = Window{};
    state.windows++;
    const double effective = ratio(state.lastWindow.effective, state.lastWindow.judged);
    if (effective < kMinEffectiveRatio && !state.lastWindow.direct) {
        state.givenUp = true;
        state.restorePending = true;
        logLine("gamecam: writes off: the game rendered with them in only %" PRIu32 " of %" PRIu32
                " frames (they come after the game has used its camera)",
                state.lastWindow.effective, state.lastWindow.judged);
    } else if (effective < kDirectRatio && state.lastWindow.direct) {
        state.directFailed = true;
        logLine("gamecam: direct control reached the game in only %" PRIu32 " of %" PRIu32 " frames: not used again",
                state.lastWindow.effective, state.lastWindow.judged);
    }
}

// Before direct control: is the game's rotation exactly viewFromAngles of its yaw and pitch (no roll, same signs)?
void checkRotation(WriteState &state, const Observed &seen) {
    if (state.wroteDirection) {
        return;
    }
    float rebuilt[kMatrixFloats] = {};
    viewFromAngles(seen.yawRad, seen.pitchRad, rebuilt);
    state.window.rotationChecks++;
    state.window.rotationMatches += rotationDifference(rebuilt, seen.view) <= kRotationMatch ? 1U : 0U;
}

// Direct control needs a window of FOV writes that reached the game, a game that rebuilt its camera every frame (so a
// written direction never feeds back into its own), and a rotation that is exactly its yaw and pitch.
bool readyForDirect(const WriteState &state) {
    const Window &last = state.lastWindow;
    return state.windows != 0 && !state.directFailed && !last.direct &&
           ratio(last.effective, last.judged) >= kDirectRatio &&
           ratio(last.rebuilds, last.rebuilds + last.keeps) >= kDirectRatio &&
           ratio(last.rotationMatches, last.rotationChecks) >= kDirectRatio;
}

void setDirect(WriteState &state, bool direct) {
    if (direct == state.direct) {
        return;
    }
    state.direct = direct;
    logLine(direct ? "gamecam: direct control on: the game camera points where the headset looks"
                   : "gamecam: direct control off: back to the head-coupled camera");
}

void logWrites(WriteState &state, const Observed &seen) {
    if (seen.frame % kSummaryEveryFrames != 0 || state.summaries >= kMaxSummaries || state.writes == 0) {
        return;
    }
    state.summaries++;
    const Window &last = state.lastWindow;
    logLine("gamecam: writes (%s): FOV %.1f deg (game's own %.1f), %" PRIu32 " writes; last window: in effect %.0f%% "
            "of %" PRIu32 " frames, game rebuilt its camera %.0f%%, rotation check %.0f%% of %" PRIu32 "; %" PRIu32
            " refused, mode %d",
            state.direct ? "direct control" : "culling FOV", state.targetFov, state.gameFov, state.writes,
            kPercent * ratio(last.effective, last.judged), last.judged,
            kPercent * ratio(last.rebuilds, last.rebuilds + last.keeps),
            kPercent * ratio(last.rotationMatches, last.rotationChecks), last.rotationChecks, state.refusals,
            seen.cameraMode);
}

// The game's own FOV comes back when the game rebuilds its camera, or is put back here when the mod stops writing.
void restoreGameFov(WriteState &state) {
    state.restorePending = false;
    CameraStruct cam{};
    if (state.location != nullptr && state.gameFov > 0.0f && readCamera(state.location, cam) &&
        holdsOurValues(state, cam)) {
        write(state.location, kFovOffset, &state.gameFov, sizeof state.gameFov);
    }
}

void aimAtHeadset(WriteState &state, const Observed &seen, const EyeViews &eyes) {
    centreAngles(eyes, state.target.yaw, state.target.pitch);
    state.target.pitch = std::fmax(-kMaxPitchRad, std::fmin(kMaxPitchRad, state.target.pitch));
    float aimed[kMatrixFloats] = {};
    viewFromAngles(state.target.yaw, state.target.pitch, aimed);
    state.targetFov = cullingFovDeg(aimed, eyes, seen.aspect);
}

}  // namespace

void updateWrites(const Observed &seen, const EyeViews &eyes, bool vrActive) {
    WriteState &state = writes();
    state.gameThread = GetCurrentThreadId();
    judgeLastWrite(state, seen);
    checkRotation(state, seen);
    closeWindow(state);
    state.firstWriteOfFrame = true;
    state.expected = state.direct && state.haveBase ? state.base : Angles{seen.yawRad, seen.pitchRad};
    const unsigned char *location = lockedCamera();
    const bool enable = vrActive && eyes.valid && !state.givenUp && location != nullptr;
    if (!enable && state.enabled) {
        state.restorePending = true;
    }
    state.enabled = enable;
    setDirect(state, enable && !state.directFailed && (state.direct || readyForDirect(state)));
    if (enable) {
        state.location = location;
        if (state.direct) {
            aimAtHeadset(state, seen, eyes);
        } else {
            state.targetFov = cullingFovDeg(seen.view, eyes, seen.aspect);
        }
    }
    logWrites(state, seen);
}

void writeCamera() {
    WriteState &state = writes();
    if (GetCurrentThreadId() != state.gameThread) {
        return;
    }
    if (state.restorePending) {
        restoreGameFov(state);
    }
    CameraStruct cam{};
    if (!state.enabled || !readCamera(state.location, cam)) {
        return;
    }
    const Observed seen = latestObserved();
    if (holdsOurValues(state, cam)) {
        state.window.keeps += state.firstWriteOfFrame ? 1U : 0U;
        state.firstWriteOfFrame = false;
    } else if (looksLikeCamera(cam, state.expected, seen)) {
        if (state.firstWriteOfFrame) {
            noteGameValues(state, cam);
        }
    } else {
        refuse(state);
        return;
    }
    state.refusalsInRow = 0;
    writeValues(state, cam);
}

bool directControl() {
    const WriteState &state = writes();
    return state.enabled && state.direct;
}

bool gameRotation(const Observed &block, float (&view)[kMatrixFloats]) {
    const WriteState &state = writes();
    if (!state.wroteDirection || !state.haveBase ||
        std::fabs(wrapRad(block.yawRad - state.written.yaw)) > kAngleMatchRad ||
        std::fabs(block.pitchRad - state.written.pitch) > kAngleMatchRad) {
        return false;
    }
    viewFromAngles(state.base.yaw, state.base.pitch, view);
    return true;
}

}  // namespace gamecam
