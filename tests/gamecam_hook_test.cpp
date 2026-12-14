// gamecam_hook_test.cpp - the camera hook end to end on a function of the test program: MinHook, the assembly thunks
// and the camera swap, without the game.
#include "test.h"
#include "gamecam/gamecam_internal.h"

namespace {
constexpr double kCamX = 12.5;
constexpr double kCamY = 3.25;
constexpr double kCamZ = -40.0;
constexpr float kGameYaw = 0.5f;
constexpr float kGameFovDeg = 55.0f;
constexpr float kNearM = 0.3f;
constexpr float kFarM = 2000.0f;
constexpr float kEyeYaw = -1.0f;
constexpr float kEyeTan = 1.2f;
constexpr float kAspect = 1.8f;
constexpr float kTolerance = 1e-5f;
constexpr std::size_t kCameraArgument = 3;  // r9, as in the game

// The stand-in for the game's renderer: the camera in the fourth argument, like render(renderer, cmd, world, camera).
// What it saw is kept for the checks.
struct Seen {
    float yaw = 0.0f;
    float fov = 0.0f;
    float floatArgument = 0.0f;
};

Seen &seen() {
    static Seen instance;
    return instance;
}

__declspec(noinline) float renderStandIn(const void *renderer, const void *commands, const void *world,
                                         const gamecam::CameraStruct *camera, float time) {
    seen().yaw = camera->yaw;
    seen().fov = camera->fov;
    seen().floatArgument = time;
    return renderer == commands ? 0.0f : static_cast<float>(world != nullptr);
}

using Render = float (*)(const void *, const void *, const void *, const gamecam::CameraStruct *, float);

gamecam::CameraStruct gameCamera() {
    gamecam::CameraStruct cam{};
    cam.position[0] = kCamX;
    cam.position[1] = kCamY;
    cam.position[2] = kCamZ;
    cam.yaw = kGameYaw;
    cam.fov = kGameFovDeg;
    cam.nearZ = kNearM;
    cam.farZ = kFarM;
    return cam;
}

gamecam::Observed observed() {
    gamecam::Observed seenCamera{};
    seenCamera.position[0] = kCamX;
    seenCamera.position[1] = kCamY;
    seenCamera.position[2] = kCamZ;
    seenCamera.yawRad = kGameYaw;
    seenCamera.fovYDeg = kGameFovDeg;
    seenCamera.aspect = kAspect;
    seenCamera.frame = 1;
    return seenCamera;
}

gamecam::EyeViews eyes() {
    gamecam::EyeViews views{};
    for (std::size_t eye = 0; eye < 2; eye++) {
        gamecam::viewFromAngles(kEyeYaw, 0.0f, views.view[eye]);
        views.tanH[eye] = kEyeTan;
        views.tanV[eye] = kEyeTan;
    }
    views.valid = true;
    return views;
}

float callThroughPointer(const gamecam::CameraStruct &cam, float time) {
    volatile Render render = renderStandIn;  // a real call, not one the compiler can see through
    int renderer = 0;
    int world = 0;
    return render(&renderer, nullptr, &world, &cam, time);
}
}  // namespace

TEST(gamecam_hook_finds_and_swaps_the_camera_argument) {
    constexpr float kTime = 7.5f;
    gamecam::onCameraBlock(observed(), eyes(), false);  // this thread is the game thread now
    gamecam::CallChain chain{};
    const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    chain[0].begin = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&renderStandIn) - base);
    CHECK(gamecam::inspect(chain, 1));
    const gamecam::CameraStruct cam = gameCamera();
    callThroughPointer(cam, kTime);
    const std::array<gamecam::SlotStats, gamecam::kSlots> stats = gamecam::inspectionStats();
    CHECK(stats[0].calls == 1);
    CHECK(stats[0].matches[kCameraArgument] == 1);
    CHECK(seen().yaw == kGameYaw);  // inspection changes nothing

    gamecam::keepCameraHook(0, kCameraArgument);
    gamecam::startSwap();
    gamecam::updateSwap(observed(), eyes(), true);
    callThroughPointer(cam, kTime);
    CHECK_NEAR(seen().yaw, kEyeYaw, kTolerance);  // the renderer looked where the eyes look
    CHECK(seen().fov > kGameFovDeg);              // with a FOV that covers them
    CHECK(seen().floatArgument == kTime);         // the other arguments are untouched
    CHECK(cam.yaw == kGameYaw);                   // the game's own camera too
    CHECK(gamecam::directControl());

    gamecam::removeHooks();
    callThroughPointer(cam, kTime);
    CHECK(seen().yaw == kGameYaw);
}
