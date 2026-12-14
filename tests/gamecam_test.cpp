// gamecam_test.cpp - tests for src/gamecam/camera_match.h.
#include "test.h"
#include "gamecam/camera_match.h"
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
    for (std::size_t i = 0; i < 3; i++) {
        block[gamecam::kBlockBack + i * gamecam::kBlockColumn] = -forward[i];
    }
    block[gamecam::kBlockProjY] = 1.0f / std::tan(kCamFovDeg / 2.0f / gamecam::kDegPerRad);
    block[gamecam::kBlockPosition] = static_cast<float>(kCamX);
    const Observed seen = gamecam::observe(block.data());
    CHECK_NEAR(seen.yawRad, kCamYaw, kTolerance);
    CHECK_NEAR(seen.pitchRad, kCamPitch, kTolerance);
    CHECK_NEAR(seen.fovYDeg, kCamFovDeg, 1e-3);
    CHECK_NEAR(seen.position[0], kCamX, 1e-4);
}
