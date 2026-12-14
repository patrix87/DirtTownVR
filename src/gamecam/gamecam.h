// gamecam.h - the game's own camera, found in its memory: the mod widens the field of view it culls with and points it
// where the headset looks.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace gamecam {

constexpr std::size_t kMatrixFloats = 9;  // a 3x3 rotation, row-major

// The game camera as the mod sees it in the scene-constants block of one frame, before the mod changes it.
struct Observed {
    double position[3] = {0.0, 0.0, 0.0};  // game world, metres
    float yawRad = 0.0f;                   // heading in the game's convention: atan2(forward.x, -forward.z)
    float pitchRad = 0.0f;                 // elevation: asin(forward.y)
    float fovYDeg = 0.0f;                  // vertical field of view of the game's projection, degrees
    float aspect = 0.0f;                   // tan(horizontal half FOV) / tan(vertical half FOV) of that projection
    float view[kMatrixFloats] = {1, 0, 0, 0, 1,
                                 0, 0, 0, 1};  // rotation view <- game world, row-major: rows right, up, back
    std::uint64_t frame = 0;
    bool inVehicle = false;
    int cameraMode = 0;  // the mod's camera kind: 0 near (first person, on foot), 1 chase, 2 cockpit
};

// The two eyes as the mod rendered them in the last frame.
struct EyeViews {
    float view[2][kMatrixFloats] = {};  // rotation eye view <- game world, row-major: rows right, up, back
    float tanH[2] = {0.0f, 0.0f};       // half-extent tangents of each eye's rendered (symmetric) frustum
    float tanV[2] = {0.0f, 0.0f};
    bool valid = false;  // both eyes were rendered recently
};

// Where the log lines go (any thread).
void setLogger(void (*sink)(const char *));

// Game thread, once per frame with the eye-0 camera block. Follows the candidates found so far and the camera the
// probe has locked onto, checks that the last culling FOV reached the game, and decides the next one. vrActive: the
// headset view is shown (not flat mode); the game's own FOV is put back when it is not.
void onCameraBlock(const Observed &seen, const EyeViews &eyes, bool vrActive);

// Game thread, from the SDL calls that start a frame's rendering: writes into the game's camera.
void beforeRender();

// True while the mod points the game camera where the headset looks (direct control). The head-coupled camera's mouse
// injection is not needed then, and the mouse and stick turn only the game's own direction, the base of the view.
bool directControl();

// Game thread, for a camera block (as uploaded, before the mod changes it): when it shows the direction the mod wrote,
// the game's own rotation, which the block would have held otherwise (view <- world, rows right, up, back). False for
// blocks of other cameras and when no direction was written.
bool gameRotation(const Observed &block, float (&view)[kMatrixFloats]);

constexpr float kPiRad = 3.14159265358979f;

// Block offsets of the scene-constants block (see src/mod/camera_block.h).
constexpr std::size_t kBlockProjX = 0;
constexpr std::size_t kBlockProjY = 5;
constexpr std::size_t kBlockViewRotation = 48;  // column c at 48 + 4c holds (right[c], up[c], back[c])
constexpr std::size_t kBlockColumn = 4;
constexpr std::size_t kBlockPosition = 64;
constexpr float kDegPerRad = 180.0f / kPiRad;

// The observed camera from a scene-constants block that dtvr::isCameraBlock accepted (at least 67 floats; the block is
// 436 or 532).
inline Observed observe(const float *block) {
    Observed seen{};
    for (std::size_t i = 0; i < 3; i++) {
        seen.position[i] = static_cast<double>(block[kBlockPosition + i]);
        for (std::size_t j = 0; j < 3; j++) {
            seen.view[i * 3 + j] = block[kBlockViewRotation + j * kBlockColumn + i];
        }
    }
    const float forwardX = -seen.view[6];
    const float forwardY = -seen.view[7];
    const float forwardZ = -seen.view[8];
    seen.yawRad = std::atan2(forwardX, -forwardZ);
    seen.pitchRad = std::asin(std::fmax(-1.0f, std::fmin(1.0f, forwardY)));
    const float projY = block[kBlockProjY];
    const float projX = block[kBlockProjX];
    seen.fovYDeg = projY > 0.0f ? 2.0f * std::atan(1.0f / projY) * kDegPerRad : 0.0f;
    seen.aspect = projX > 0.0f ? projY / projX : 0.0f;
    return seen;
}

}  // namespace gamecam
