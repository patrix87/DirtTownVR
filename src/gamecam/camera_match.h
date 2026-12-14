// camera_match.h - recognising the game's camera struct in raw memory (pure logic, unit tested).
#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include "gamecam.h"

namespace gamecam {

// The camera the game's scene renderer takes as an argument. Layout found by the dirttown-vr-mod project (MIT licence,
// Copyright (c) 2026 Dirt Town VR Mod contributors) for game builds 27140130 to 27290801: the position as four doubles
// (the fourth is SIMD padding), then six floats. Units: game world metres; yaw and pitch in radians in the convention
// of Observed; fov in degrees; nearZ and farZ in metres.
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

constexpr std::size_t kStructAlign = 8;     // it starts with doubles, so on an 8-byte boundary
constexpr std::size_t kMaxCandidates = 32;  // per search: more than that means the position test is too loose
constexpr float kHalfPiRad = kPiRad / 2.0f;
constexpr float kPitchSlackRad = 0.01f;  // a pitch a hair past straight up or down still counts
constexpr float kMinFovDeg = 1.0f;
constexpr float kMaxFovDeg = 179.0f;
constexpr float kMaxNearM = 10.0f;  // the game's near plane is centimetres; 10 m rules out unrelated floats

using Offsets = std::array<std::size_t, kMaxCandidates>;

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

// Offsets in [data, data + size) where a CameraStruct starts whose position is within toleranceM of the observed
// camera. data must sit on an 8-byte boundary of the address space. Returns how many were written to out.
inline std::size_t findCandidates(const unsigned char *data, std::size_t size, const Observed &seen, double toleranceM,
                                  Offsets &out) {
    std::size_t count = 0;
    for (std::size_t offset = 0; offset + sizeof(CameraStruct) <= size && count < out.size(); offset += kStructAlign) {
        double first = 0.0;
        std::memcpy(&first, data + offset, sizeof first);
        if (std::fabs(first - seen.position[0]) <= toleranceM &&
            positionNear(readStruct(data + offset), seen, toleranceM)) {
            out[count] = offset;
            count++;
        }
    }
    return count;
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
