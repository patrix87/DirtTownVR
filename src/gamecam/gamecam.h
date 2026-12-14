// gamecam.h - finding the game's own camera in its memory. Probe stage: it searches and logs, it writes nothing.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace gamecam {

// The game camera as the mod sees it in the scene-constants block of one frame, before the mod changes it.
struct Observed {
    double position[3] = {0.0, 0.0, 0.0};  // game world, metres
    float yawRad = 0.0f;                   // heading in the game's convention: atan2(forward.x, -forward.z)
    float pitchRad = 0.0f;                 // elevation: asin(forward.y)
    float fovYDeg = 0.0f;                  // vertical field of view of the game's projection, degrees
    std::uint64_t frame = 0;
    bool inVehicle = false;
    int cameraMode = 0;  // the mod's camera kind: 0 near (first person, on foot), 1 chase, 2 cockpit
};

// Where the log lines go (any thread).
void setLogger(void (*sink)(const char *));

// Game thread, once per frame with the eye-0 camera block. Checks the candidates found so far, looks at the game
// thread's stack now and then, and starts a background search of the game's memory when the camera changes kind.
void onCameraBlock(const Observed &seen);

constexpr float kPiRad = 3.14159265358979f;

// Block offsets of the scene-constants block (see src/mod/camera_block.h).
constexpr std::size_t kBlockProjY = 5;
constexpr std::size_t kBlockBack = 50;  // back = (f[50], f[54], f[58]), forward = -back
constexpr std::size_t kBlockColumn = 4;
constexpr std::size_t kBlockPosition = 64;
constexpr float kDegPerRad = 180.0f / kPiRad;

// The observed camera from a scene-constants block that dtvr::isCameraBlock accepted (at least 67 floats; the block is
// 436 or 532).
inline Observed observe(const float *block) {
    Observed seen{};
    for (std::size_t i = 0; i < 3; i++) {
        seen.position[i] = static_cast<double>(block[kBlockPosition + i]);
    }
    const float forwardX = -block[kBlockBack];
    const float forwardY = -block[kBlockBack + kBlockColumn];
    const float forwardZ = -block[kBlockBack + 2 * kBlockColumn];
    seen.yawRad = std::atan2(forwardX, -forwardZ);
    seen.pitchRad = std::asin(std::fmax(-1.0f, std::fmin(1.0f, forwardY)));
    seen.fovYDeg = block[kBlockProjY] > 0.0f ? 2.0f * std::atan(1.0f / block[kBlockProjY]) * kDegPerRad : 0.0f;
    return seen;
}

}  // namespace gamecam
