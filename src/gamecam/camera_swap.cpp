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

constexpr double kSwapToleranceM = 3.0;   // the game camera, not a preview or mirror camera (a vehicle at 60 m/s moves
                                          // 1 m per game step)
constexpr float kAngleMatchRad = 0.002f;  // the view rotation round-trip keeps it within 1e-5
constexpr float kMaxPitchRad = 1.55f;     // just short of straight up or down, where the game's yaw is undefined
constexpr std::uint64_t kSummaryEveryFrames = 1800;
constexpr std::uint32_t kMaxSummaries = 15;
constexpr std::size_t kCameraAlign = 32;  // the game loads the position with 32-byte SIMD instructions

struct Angles {
    float yaw = 0.0f;
    float pitch = 0.0f;
};

// One frame's swap: the direction the renderer got, and the game's own direction it replaced.
struct Swap {
    bool valid = false;
    Angles written;
    Angles base;
    std::uint64_t frame = 0;  // Observed::frame of the camera block before it
};

struct SwapState {
    alignas(kCameraAlign) CameraStruct copy{};
    bool active = false;  // the renderer is hooked
    bool enabled = false;
    Angles target;
    float targetFov = 0.0f;
    float writtenFov = 0.0f;
    float gameFov = 0.0f;
    // The last two frames' swaps: a camera block can come from the frame before (the mod pushes a pass's last uniforms
    // again), and those blocks need the game's rotation back too.
    Swap current;
    Swap previous;
    std::uint64_t frame = 0;  // the frame of the last camera block
    std::uint32_t swaps = 0;
    std::uint32_t rejected = 0;  // calls whose argument was not the game camera
    std::uint32_t summaries = 0;
};

SwapState &swapState() {
    static SwapState instance;
    return instance;
}

bool shows(const Observed &block, const Swap &swap) {
    return swap.valid && std::fabs(wrapRad(block.yawRad - swap.written.yaw)) <= kAngleMatchRad &&
           std::fabs(block.pitchRad - swap.written.pitch) <= kAngleMatchRad;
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
            "(game's own %.1f; rendered %.1f), head %.0f deg from the game's direction, mode %d%s",
            state.swaps, state.rejected, state.writtenFov, state.gameFov, seen.fovYDeg,
            std::fabs(wrapRad(state.current.written.yaw - state.current.base.yaw)) * kDegPerRad, seen.cameraMode,
            state.enabled ? "" : " (not swapping: flat mode or no headset view)");
}

}  // namespace

void startSwap() {
    swapState().active = true;
}

void swapCamera(Registers &registers, std::size_t argument) {
    SwapState &state = swapState();
    CameraStruct cam{};
    if (!readCamera(registers.integer[argument], cam) || !plausible(cam) ||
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
    state.current = Swap{true, state.target, Angles{cam.yaw, cam.pitch}, state.frame};
    state.writtenFov = state.copy.fov;
    state.gameFov = cam.fov;
    state.swaps++;
}

void updateSwap(const Observed &seen, const EyeViews &eyes, bool vrActive) {
    SwapState &state = swapState();
    state.frame = seen.frame;
    state.enabled = state.active && vrActive && eyes.valid;
    if (state.enabled) {
        aimAtHeadset(state, seen, eyes);
    }
    logSwap(state, seen);
}

bool directControl() {
    return swapState().enabled;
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
