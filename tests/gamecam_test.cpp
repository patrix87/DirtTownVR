// gamecam_test.cpp - tests for src/gamecam/camera_match.h.
#include "test.h"
#include "gamecam/camera_match.h"
#include "gamecam/culling.h"
#include <vector>

using gamecam::CameraStruct;
using gamecam::Observed;

namespace {
constexpr double kCamX = 74.577;
constexpr double kCamY = 9.107;
constexpr double kCamZ = 163.145;
constexpr float kCamYaw = 1.25f;
constexpr float kCamPitch = -0.2f;
constexpr float kCamFovDeg = 70.0f;
constexpr float kCamNear = 0.1f;
constexpr float kCamFar = 2000.0f;
constexpr double kTightM = 0.05;
constexpr double kFarOffM = 0.5;
constexpr float kTightRad = 0.01f;
constexpr float kQuarterTightRad = kTightRad / 4.0f;
constexpr std::size_t kBufferBytes = 512;
constexpr std::size_t kPlacedAt = 136;  // a multiple of 8
constexpr float kTolerance = 1e-5f;
constexpr std::size_t kBlockFloats = 532;  // the full game's 2128-byte block
constexpr float kAspect = 1.5f;

Observed observedCamera() {
    Observed seen{};
    seen.position[0] = kCamX;
    seen.position[1] = kCamY;
    seen.position[2] = kCamZ;
    seen.yawRad = kCamYaw;
    seen.pitchRad = kCamPitch;
    return seen;
}

CameraStruct gameCamera() {
    CameraStruct cam{};
    cam.position[0] = kCamX;
    cam.position[1] = kCamY;
    cam.position[2] = kCamZ;
    cam.yaw = kCamYaw;
    cam.pitch = kCamPitch;
    cam.fov = kCamFovDeg;
    cam.nearZ = kCamNear;
    cam.farZ = kCamFar;
    return cam;
}

std::vector<unsigned char> memoryWith(const CameraStruct &cam, std::size_t offset) {
    std::vector<unsigned char> bytes(kBufferBytes, 0);
    std::memcpy(bytes.data() + offset, &cam, sizeof cam);
    return bytes;
}
}  // namespace

TEST(gamecam_finds_the_struct_where_it_is) {
    const std::vector<unsigned char> bytes = memoryWith(gameCamera(), kPlacedAt);
    gamecam::Offsets hits{};
    const std::size_t count = gamecam::findCandidates(bytes.data(), bytes.size(), observedCamera(), kTightM, hits);
    CHECK(count == 1);
    CHECK(hits[0] == kPlacedAt);
}

TEST(gamecam_ignores_a_struct_off_the_8_byte_grid) {
    const std::vector<unsigned char> bytes = memoryWith(gameCamera(), kPlacedAt + 4);
    gamecam::Offsets hits{};
    CHECK(gamecam::findCandidates(bytes.data(), bytes.size(), observedCamera(), kTightM, hits) == 0);
}

TEST(gamecam_position_tolerance) {
    CameraStruct cam = gameCamera();
    cam.position[2] += kFarOffM;
    CHECK(!gamecam::positionNear(cam, observedCamera(), kTightM));
    CHECK(gamecam::positionNear(cam, observedCamera(), 2.0 * kFarOffM));
}

TEST(gamecam_angles_match_across_the_wrap) {
    CameraStruct cam = gameCamera();
    Observed seen = observedCamera();
    cam.yaw = gamecam::kPiRad - kTightRad / 2.0f;
    seen.yawRad = -gamecam::kPiRad + kQuarterTightRad;
    CHECK(gamecam::anglesNear(cam, seen, kTightRad));
    seen.yawRad = 0.0f;
    CHECK(!gamecam::anglesNear(cam, seen, kTightRad));
}

TEST(gamecam_plausible_camera) {
    CameraStruct cam = gameCamera();
    CHECK(gamecam::plausible(cam));
    cam.farZ = 0.0f;
    CHECK(!gamecam::plausible(cam));
    cam = gameCamera();
    cam.fov = gamecam::kMaxFovDeg + 1.0f;
    CHECK(!gamecam::plausible(cam));
}

TEST(gamecam_observes_the_block_camera) {
    std::vector<float> block(kBlockFloats, 0.0f);
    const float forward[3] = {std::sin(kCamYaw) * std::cos(kCamPitch), std::sin(kCamPitch),
                              -std::cos(kCamYaw) * std::cos(kCamPitch)};
    constexpr std::size_t kBackRow = 2;
    for (std::size_t i = 0; i < 3; i++) {
        block[gamecam::kBlockViewRotation + i * gamecam::kBlockColumn + kBackRow] = -forward[i];
    }
    block[gamecam::kBlockProjY] = 1.0f / std::tan(kCamFovDeg / 2.0f / gamecam::kDegPerRad);
    block[gamecam::kBlockProjX] = block[gamecam::kBlockProjY] / kAspect;
    block[gamecam::kBlockPosition] = static_cast<float>(kCamX);
    const Observed seen = gamecam::observe(block.data());
    CHECK_NEAR(seen.yawRad, kCamYaw, kTolerance);
    CHECK_NEAR(seen.pitchRad, kCamPitch, kTolerance);
    CHECK_NEAR(seen.fovYDeg, kCamFovDeg, 1e-3);
    CHECK_NEAR(seen.position[0], kCamX, 1e-4);
    CHECK_NEAR(seen.aspect, kAspect, kTolerance);
}

namespace {
constexpr float kEyeTan = 1.0f;  // a 90 deg eye
constexpr float kTiltRad = 0.3f;
constexpr float kQuarterTurnRad = gamecam::kPiRad / 2.0f;

gamecam::EyeViews eyesLooking(float yawRad, float pitchRad) {
    gamecam::EyeViews eyes{};
    for (std::size_t eye = 0; eye < 2; eye++) {
        gamecam::viewFromAngles(yawRad, pitchRad, eyes.view[eye]);
        eyes.tanH[eye] = kEyeTan;
        eyes.tanV[eye] = kEyeTan;
    }
    eyes.valid = true;
    return eyes;
}
}  // namespace

TEST(gamecam_culling_covers_eyes_looking_along_the_camera) {
    float game[gamecam::kMatrixFloats] = {};
    gamecam::viewFromAngles(0.0f, 0.0f, game);
    const float expected = 2.0f * std::atan(kEyeTan) * gamecam::kDegPerRad + gamecam::kCullingMarginDeg;
    CHECK_NEAR(gamecam::cullingFovDeg(game, eyesLooking(0.0f, 0.0f), kAspect), expected, 1e-3);
}

TEST(gamecam_culling_widens_for_eyes_looking_up) {
    float game[gamecam::kMatrixFloats] = {};
    gamecam::viewFromAngles(0.0f, 0.0f, game);
    const float level = gamecam::cullingFovDeg(game, eyesLooking(0.0f, 0.0f), kAspect);
    const float tilted = gamecam::cullingFovDeg(game, eyesLooking(0.0f, kTiltRad), kAspect);
    CHECK(tilted > level);
}

TEST(gamecam_culling_gives_up_on_eyes_looking_sideways) {
    float game[gamecam::kMatrixFloats] = {};
    gamecam::viewFromAngles(0.0f, 0.0f, game);
    CHECK(gamecam::cullingFovDeg(game, eyesLooking(kQuarterTurnRad, 0.0f), kAspect) == gamecam::kMaxCullingFovDeg);
}

TEST(gamecam_culling_uses_the_aspect_for_wide_eyes) {
    float game[gamecam::kMatrixFloats] = {};
    gamecam::viewFromAngles(0.0f, 0.0f, game);
    gamecam::EyeViews eyes = eyesLooking(0.0f, 0.0f);
    eyes.tanH[0] = kAspect * kEyeTan * 2.0f;  // twice as wide as the game's frustum at the eye's vertical extent
    const float expected = 2.0f * std::atan(2.0f * kEyeTan) * gamecam::kDegPerRad + gamecam::kCullingMarginDeg;
    CHECK_NEAR(gamecam::cullingFovDeg(game, eyes, kAspect), expected, 1e-3);
}

TEST(gamecam_view_from_angles_matches_the_block_convention) {
    float view[gamecam::kMatrixFloats] = {};
    gamecam::viewFromAngles(kCamYaw, kCamPitch, view);
    std::vector<float> block(kBlockFloats, 0.0f);
    for (std::size_t row = 0; row < 3; row++) {
        for (std::size_t col = 0; col < 3; col++) {
            block[gamecam::kBlockViewRotation + col * gamecam::kBlockColumn + row] = view[row * 3 + col];
        }
    }
    const Observed seen = gamecam::observe(block.data());
    CHECK_NEAR(seen.yawRad, kCamYaw, kTolerance);
    CHECK_NEAR(seen.pitchRad, kCamPitch, kTolerance);
    CHECK(gamecam::rotationDifference(view, seen.view) == 0.0f);
    // up = back x right, a right-handed camera
    const float crossX = view[7] * view[2] - view[8] * view[1];
    CHECK_NEAR(crossX, view[3], kTolerance);
}

TEST(gamecam_centre_of_the_eyes) {
    gamecam::EyeViews eyes = eyesLooking(0.0f, 0.0f);
    gamecam::viewFromAngles(kTiltRad, kCamPitch, eyes.view[0]);
    gamecam::viewFromAngles(-kTiltRad, kCamPitch, eyes.view[1]);
    float yaw = 1.0f;
    float pitch = 0.0f;
    gamecam::centreAngles(eyes, yaw, pitch);
    CHECK_NEAR(yaw, 0.0f, kTolerance);
    // the mean of two forward axes turned apart is shorter horizontally, so it points a little steeper
    const float expectedPitch = std::atan2(std::sin(kCamPitch), std::cos(kTiltRad) * std::cos(kCamPitch));
    CHECK_NEAR(pitch, expectedPitch, kTolerance);
}

TEST(gamecam_rotation_difference) {
    float first[gamecam::kMatrixFloats] = {};
    float second[gamecam::kMatrixFloats] = {};
    gamecam::viewFromAngles(kCamYaw, kCamPitch, first);
    gamecam::viewFromAngles(kCamYaw, kCamPitch, second);
    CHECK(gamecam::rotationDifference(first, second) == 0.0f);
    gamecam::viewFromAngles(kCamYaw + kTiltRad, kCamPitch, second);
    CHECK(gamecam::rotationDifference(first, second) > kTightRad);
}
