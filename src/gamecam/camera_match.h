// camera_match.h - the game's camera struct: recognising it, and its rotation (pure logic, unit tested).
#pragma once
#include <cmath>
#include <cstddef>
#include <cstring>
#include "gamecam.h"

namespace gamecam {

// The camera the game's scene renderer takes as an argument. Layout found by the dirttown-vr-mod project (MIT licence,
// Copyright (c) 2026 Dirt Town VR Mod contributors) for game builds 27140130 to 27290801, and still the same in
// 27366926: the position as four doubles (the fourth is SIMD padding), then six floats. The renderer reads it through
// a const pointer; the struct the game keeps between frames is its camera state. Units: game world metres; yaw and
// pitch in radians in the convention of Observed; fov in degrees; nearZ and farZ in metres.
struct CameraStruct {
    double position[4];
    float yaw;
    float pitch;
    float fov;
    float pad;
    float nearZ;
    float farZ;
};

constexpr std::size_t kStructBytes = 56;  // 4 doubles and 6 floats
static_assert(sizeof(CameraStruct) == kStructBytes, "the game's layout");

constexpr std::size_t kStructAlign = 8;  // it starts with doubles, so on an 8-byte boundary
constexpr float kHalfPiRad = kPiRad / 2.0f;
constexpr float kPitchSlackRad = 0.01f;  // a pitch a hair past straight up or down still counts
constexpr float kMinFovDeg = 1.0f;
constexpr float kMaxFovDeg = 179.0f;
constexpr float kMaxNearM = 10.0f;  // the game's near plane is centimetres; 10 m rules out unrelated floats

// An angle difference brought into [-pi, pi].
inline float wrapRad(float angleRad) {
    return std::remainder(angleRad, 2.0f * kPiRad);
}

inline CameraStruct readStruct(const unsigned char *bytes) {
    CameraStruct cam{};
    std::memcpy(&cam, bytes, sizeof cam);
    return cam;
}

inline bool positionNear(const CameraStruct &cam, const Observed &seen, double toleranceM) {
    for (std::size_t i = 0; i < 3; i++) {
        if (!(std::fabs(cam.position[i] - seen.position[i]) <= toleranceM)) {
            return false;
        }
    }
    return true;
}

inline bool anglesNear(const CameraStruct &cam, const Observed &seen, float toleranceRad) {
    return std::fabs(wrapRad(cam.yaw - seen.yawRad)) <= toleranceRad &&
           std::fabs(cam.pitch - seen.pitchRad) <= toleranceRad;
}

// The floats after the position look like a camera: a finite heading, a pitch within straight up and down, a field of
// view in degrees, and a near plane in front of a farther far plane.
inline bool plausible(const CameraStruct &cam) {
    return std::isfinite(cam.yaw) && std::fabs(cam.pitch) <= kHalfPiRad + kPitchSlackRad && cam.fov > kMinFovDeg &&
           cam.fov < kMaxFovDeg && cam.nearZ > 0.0f && cam.nearZ < kMaxNearM && cam.farZ > cam.nearZ;
}

// The game camera's rotation from its yaw and pitch (it has no roll): view <- world, row-major, rows right, up, back.
// forward = (sin yaw cos pitch, sin pitch, -cos yaw cos pitch), right = (cos yaw, 0, sin yaw), up = back x right.
inline void viewFromAngles(float yawRad, float pitchRad, float (&view)[kMatrixFloats]) {
    const float cosYaw = std::cos(yawRad);
    const float sinYaw = std::sin(yawRad);
    const float cosPitch = std::cos(pitchRad);
    const float sinPitch = std::sin(pitchRad);
    const float rows[kMatrixFloats] = {
        cosYaw,           0.0f, sinYaw, -sinYaw * sinPitch, cosPitch, cosYaw * sinPitch, -sinYaw * cosPitch, -sinPitch,
        cosYaw * cosPitch};
    std::memcpy(view, rows, sizeof rows);
}

// The largest difference between two rotations, element by element.
inline float rotationDifference(const float (&first)[kMatrixFloats], const float (&second)[kMatrixFloats]) {
    float largest = 0.0f;
    for (std::size_t i = 0; i < kMatrixFloats; i++) {
        largest = std::fmax(largest, std::fabs(first[i] - second[i]));
    }
    return largest;
}

// The rotation a camera block would have held with the game's own direction, from the block that shows the direction
// the mod wrote: restored = block * V(written)^T * V(base). Any roll the renderer adds about the camera's own axis is
// kept; without roll this is exactly V(base).
inline void restoredRotation(const float (&block)[kMatrixFloats], float writtenYaw, float writtenPitch, float baseYaw,
                             float basePitch, float (&out)[kMatrixFloats]) {
    float written[kMatrixFloats] = {};
    float base[kMatrixFloats] = {};
    viewFromAngles(writtenYaw, writtenPitch, written);
    viewFromAngles(baseYaw, basePitch, base);
    float roll[kMatrixFloats] = {};  // block * written^T: the rotation the renderer added in camera space
    for (std::size_t i = 0; i < 3; i++) {
        for (std::size_t j = 0; j < 3; j++) {
            for (std::size_t k = 0; k < 3; k++) {
                roll[i * 3 + j] += block[i * 3 + k] * written[j * 3 + k];
            }
        }
    }
    for (std::size_t i = 0; i < 3; i++) {
        for (std::size_t j = 0; j < 3; j++) {
            out[i * 3 + j] = 0.0f;
            for (std::size_t k = 0; k < 3; k++) {
                out[i * 3 + j] += roll[i * 3 + k] * base[k * 3 + j];
            }
        }
    }
}

// Yaw and pitch (radians, the game's convention) of the direction between the two eyes: the mean of their forward
// axes. The eyes of a headset look the same way, so the mean is never near zero; eye 0 is used if it is.
inline void centreAngles(const EyeViews &eyes, float &yawRad, float &pitchRad) {
    constexpr std::size_t kBackRow = 6;  // view[6..8]: the back axis in world
    constexpr float kMinLength = 0.1f;
    float forward[3] = {0.0f, 0.0f, 0.0f};
    for (std::size_t j = 0; j < 3; j++) {
        forward[j] = -(eyes.view[0][kBackRow + j] + eyes.view[1][kBackRow + j]);
    }
    float length = std::sqrt(forward[0] * forward[0] + forward[1] * forward[1] + forward[2] * forward[2]);
    if (length < kMinLength) {
        for (std::size_t j = 0; j < 3; j++) {
            forward[j] = -eyes.view[0][kBackRow + j];
        }
        length = 1.0f;
    }
    yawRad = std::atan2(forward[0], -forward[2]);
    pitchRad = std::asin(std::fmax(-1.0f, std::fmin(1.0f, forward[1] / length)));
}

}  // namespace gamecam
