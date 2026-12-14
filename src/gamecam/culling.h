// culling.h - the field of view the game must cull with to draw everything the headset shows (pure, unit tested).
#pragma once
#include <algorithm>
#include "gamecam.h"

namespace gamecam {

// The game's projection degenerates towards 180 degrees; past 170 the culling gains almost nothing.
constexpr float kMaxCullingFovDeg = 170.0f;
// The FOV is worked out from the last frame's eyes: one frame of fast head turn (300 deg/s at 90 Hz is 3.3 deg) on each
// side, plus some slack.
constexpr float kCullingMarginDeg = 10.0f;
// A corner ray this close to sideways (or behind) the game camera cannot be covered by any frustum.
constexpr float kMinForward = 0.05f;

// A ray given in eye view space (x right, y up, -z forward), in the game camera's view space. Both rotations are
// view <- world, rows right, up, back.
inline void eyeRayInGame(const float (&gameView)[kMatrixFloats], const float (&eyeView)[kMatrixFloats],
                         const float (&ray)[3], float (&out)[3]) {
    float world[3] = {0.0f, 0.0f, 0.0f};  // world = eyeView^T * ray
    for (std::size_t j = 0; j < 3; j++) {
        for (std::size_t i = 0; i < 3; i++) {
            world[j] += ray[i] * eyeView[i * 3 + j];
        }
    }
    for (std::size_t i = 0; i < 3; i++) {
        out[i] = 0.0f;
        for (std::size_t j = 0; j < 3; j++) {
            out[i] += gameView[i * 3 + j] * world[j];
        }
    }
}

// The vertical FOV (degrees) for the game camera `gameView` whose frustum, at the game's aspect (tanH / tanV), contains
// both eyes' frusta, plus the margin. kMaxCullingFovDeg when it cannot.
inline float cullingFovDeg(const float (&gameView)[kMatrixFloats], const EyeViews &eyes, float aspect) {
    constexpr std::size_t kCorners = 4;
    const float safeAspect = std::max(aspect, kMinForward);
    float bound = 0.0f;
    for (std::size_t eye = 0; eye < 2; eye++) {
        for (std::size_t corner = 0; corner < kCorners; corner++) {
            const float signX = (corner & 1U) != 0 ? 1.0f : -1.0f;
            const float signY = (corner & 2U) != 0 ? 1.0f : -1.0f;
            const float ray[3] = {signX * eyes.tanH[eye], signY * eyes.tanV[eye], -1.0f};
            float game[3] = {0.0f, 0.0f, 0.0f};
            eyeRayInGame(gameView, eyes.view[eye], ray, game);
            const float forward = -game[2];
            if (forward < kMinForward) {
                return kMaxCullingFovDeg;
            }
            bound = std::max({bound, std::fabs(game[1] / forward), std::fabs(game[0] / forward) / safeAspect});
        }
    }
    return std::min(2.0f * std::atan(bound) * kDegPerRad + kCullingMarginDeg, kMaxCullingFovDeg);
}

}  // namespace gamecam
