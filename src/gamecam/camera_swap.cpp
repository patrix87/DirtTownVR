// camera_swap.cpp - the camera the game's renderer gets: a copy of the game's camera that points where the headset
// looks, with a field of view that covers both eyes.
// The game culls with its own camera: 55 deg vertical on foot and 80 in the cockpit, against 109 per eye on a Valve
// Index, so the edges of the view went missing, and the world went missing wherever the mouse, the stick or the head
// coupling's lag turned that camera away from the headset view. The renderer takes the camera through a pointer, so the
// mod hands it a copy: what the game keeps between frames (its own camera, which its mouse and stick handling turn) is
// never changed. The mod rebuilds the view and projection from the headset, so the copy only changes what is drawn.
#include "gamecam_internal.h"
#include <algorithm>
#include <cinttypes>
#include "culling.h"

namespace gamecam {
namespace {

constexpr double kSwapToleranceM = 3.0;  // the game camera, not a preview or mirror camera (a vehicle at 60 m/s moves
                                         // 1 m per game step)
// The game widens the FOV a little on its own (its 55 renders as 55.15, a swapped 130.3 as 132.1): the camera blocks
// show at least the swapped FOV, less this rounding.
constexpr float kFovSlackDeg = 0.1f;
constexpr float kAngleMatchRad = 0.002f;  // the view rotation round-trip keeps it within 1e-5
constexpr float kMaxPitchRad = 1.55f;     // just short of straight up or down, where the game's yaw is undefined
constexpr std::uint32_t kWindowFrames = 300;
constexpr double kMinEffectiveRatio = 0.9;  // the swapped camera must show in the camera blocks this often
constexpr std::uint64_t kSummaryEveryFrames = 1800;
constexpr std::uint32_t kMaxSummaries = 15;
constexpr std::size_t kCameraAlign = 32;  // the game loads the position with 32-byte SIMD instructions
// Direct control holds while the renderer got the headset's camera this recently: a camera kind whose renderer call
// does not take the game camera falls back to the head coupling.
constexpr std::uint64_t kDirectFrames = 2;
constexpr std::uint32_t kMaxMismatchLogs = 8;

struct Angles {
    float yaw = 0.0f;
    float pitch = 0.0f;
};

// One frame's swap: the camera the renderer got, and the game's own direction it replaced.
struct Swap {
    bool valid = false;
    Angles written;
    float writtenFov = 0.0f;
    Angles base;
    std::uint64_t frame = 0;  // Observed::frame of the camera block before it
};

struct SwapState {
    alignas(kCameraAlign) CameraStruct copy{};
    bool enabled = false;
    bool failed = false;
    Angles target;
    float targetFov = 0.0f;
    float gameFov = 0.0f;
    // The last two frames' swaps: a camera block can come from the frame before (the mod pushes a pass's last uniforms
    // again, and the game can upload before it renders), and both must be recognised and restored.
    Swap current;
    Swap previous;
    std::uint64_t frame = 0;         // the frame of the last camera block
    bool swappedSinceBlock = false;  // ... since the last first-of-frame camera block
    std::uint32_t swaps = 0;
    std::uint32_t rejected = 0;  // calls whose argument was not the game camera
    std::uint32_t judged = 0;
    std::uint32_t effective = 0;
    std::uint32_t mismatchLogs = 0;
    std::uint32_t summaries = 0;
};

bool shows(const Observed &block, const Swap &swap) {
    return swap.valid && std::fabs(wrapRad(block.yawRad - swap.written.yaw)) <= kAngleMatchRad &&
           std::fabs(block.pitchRad - swap.written.pitch) <= kAngleMatchRad;
}

SwapState &swapState() {
    static SwapState instance;
    return instance;
}

double ratio(std::uint32_t part, std::uint32_t whole) {
    return whole == 0 ? 0.0 : static_cast<double>(part) / static_cast<double>(whole);
}

// Did the swapped camera reach the camera blocks? Over each window of frames; below the ratio the swap stops for good.
void judgeSwap(SwapState &state, const Observed &seen) {
    if (!state.swappedSinceBlock) {
        return;
    }
    state.swappedSinceBlock = false;
    state.judged++;
    const bool current = shows(seen, state.current) && seen.fovYDeg >= state.current.writtenFov - kFovSlackDeg;
    const bool previous = shows(seen, state.previous) && seen.fovYDeg >= state.previous.writtenFov - kFovSlackDeg;
    state.effective += (current || previous) ? 1U : 0U;
    if (!current && !previous && state.mismatchLogs < kMaxMismatchLogs) {
        state.mismatchLogs++;
        logLine("gamecam:   block without the swapped camera (frame %" PRIu64
                "): yaw %.4f pitch %.4f fov %.2f; swapped "
                "yaw %.4f pitch %.4f fov %.2f (frame %" PRIu64 "), before that yaw %.4f pitch %.4f fov %.2f",
                seen.frame, seen.yawRad, seen.pitchRad, seen.fovYDeg, state.current.written.yaw,
                state.current.written.pitch, state.current.writtenFov, state.current.frame, state.previous.written.yaw,
                state.previous.written.pitch, state.previous.writtenFov);
    }
    if (state.judged < kWindowFrames) {
        return;
    }
    if (ratio(state.effective, state.judged) < kMinEffectiveRatio) {
        state.failed = true;
        logLine("gamecam: the swapped camera showed in only %" PRIu32 " of %" PRIu32 " frames", state.effective,
                state.judged);
    }
    state.judged = 0;
    state.effective = 0;
}

void aimAtHeadset(SwapState &state, const Observed &seen, const EyeViews &eyes) {
    centreAngles(eyes, state.target.yaw, state.target.pitch);
    state.target.pitch = std::clamp(state.target.pitch, -kMaxPitchRad, kMaxPitchRad);
    float aimed[kMatrixFloats] = {};
    viewFromAngles(state.target.yaw, state.target.pitch, aimed);
    state.targetFov = cullingFovDeg(aimed, eyes, seen.aspect);
}

void logSwap(SwapState &state, const Observed &seen) {
    if (seen.frame % kSummaryEveryFrames != 0 || state.summaries >= kMaxSummaries) {
        return;
    }
    state.summaries++;
    logLine("gamecam: camera hook: %" PRIu32 " swaps, %" PRIu32 " calls with another camera, culling FOV %.1f deg "
            "(game's own %.1f), head %.0f deg from the game's direction, mode %d%s",
            state.swaps, state.rejected, state.current.writtenFov, state.gameFov,
            std::fabs(wrapRad(state.current.written.yaw - state.current.base.yaw)) * kDegPerRad, seen.cameraMode,
            state.enabled ? "" : " (not swapping: flat mode or no headset view)");
}

}  // namespace

void swapCamera(Registers &registers, std::size_t argument) {
    SwapState &state = swapState();
    CameraStruct cam{};
    if (state.failed || !readCamera(registers.integer[argument], cam) || !plausible(cam) ||
        !positionNear(cam, latestObserved(), kSwapToleranceM)) {
        state.rejected++;
        return;
    }
    if (!state.enabled) {
        return;
    }
    state.copy = cam;
    state.copy.yaw = state.target.yaw;
    state.copy.pitch = state.target.pitch;
    state.copy.fov = std::max(state.targetFov, cam.fov);
    registers.integer[argument] = reinterpret_cast<std::uint64_t>(&state.copy);
    if (state.current.valid && state.current.frame != state.frame) {
        state.previous = state.current;
    }
    state.current = Swap{true, state.target, state.copy.fov, Angles{cam.yaw, cam.pitch}, state.frame};
    state.gameFov = cam.fov;
    state.swappedSinceBlock = true;
    state.swaps++;
}

void updateSwap(const Observed &seen, const EyeViews &eyes, bool vrActive) {
    SwapState &state = swapState();
    state.frame = seen.frame;
    judgeSwap(state, seen);
    state.enabled = vrActive && eyes.valid && !state.failed;
    if (state.enabled) {
        aimAtHeadset(state, seen, eyes);
    }
    logSwap(state, seen);
}

bool swapFailed() {
    return swapState().failed;
}

void resetSwap() {
    swapState() = SwapState{};
}

bool directControl() {
    const SwapState &state = swapState();
    return state.enabled && state.current.valid && state.frame - state.current.frame <= kDirectFrames;
}

bool gameRotation(const Observed &block, float (&view)[kMatrixFloats]) {
    const SwapState &state = swapState();
    for (const Swap *swap : {&state.current, &state.previous}) {
        if (shows(block, *swap)) {
            restoredRotation(block.view, swap->written.yaw, swap->written.pitch, swap->base.yaw, swap->base.pitch,
                             view);
            return true;
        }
    }
    return false;
}

}  // namespace gamecam
