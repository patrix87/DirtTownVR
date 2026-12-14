// gamecam_internal.h - what the files of src/gamecam share. Not used outside the module.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX  // std::min, not the windows.h macro
#include <windows.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include "camera_match.h"

namespace gamecam {

constexpr std::size_t kWhereChars = 160;

// A place in memory that held the camera struct when a search found it, and how well it has followed the game camera
// since (game thread).
struct Candidate {
    const unsigned char *location = nullptr;
    char where[kWhereChars] = {};  // module and offset, or the kind of allocation
    std::uint32_t checks = 0;
    std::uint32_t positionHits = 0;
    std::uint32_t angleHits = 0;
    std::uint32_t movingChecks = 0;  // checks made while the game camera was turning
    std::uint32_t movingHits = 0;    // ... where the candidate turned with it (static copies of a camera do not)
    std::uint32_t missesInRow = 0;
    CameraStruct last{};
};

using Candidates = std::array<Candidate, kMaxCandidates>;

// The game's executable as loaded.
struct ImageInfo {
    std::uintptr_t base = 0;
    std::size_t size = 0;
    std::uint32_t timeStamp = 0;  // the PE header's link time: tells game builds apart in the log
};

// gamecam.cpp
void logLine(const char *format, ...);  // one line to the mod's log (any thread)
Observed latestObserved();              // the newest observed camera (any thread)
ImageInfo gameImage();
bool readCamera(const unsigned char *location, CameraStruct &out);  // false when the memory cannot be read

// tracking.cpp: the candidates and the camera the probe locked onto (game thread)
void trackCandidates(const Observed &seen);
const unsigned char *lockedCamera();  // nullptr until a candidate has followed the moving camera long enough
void dropLock(const char *why);
void logTracking(const Observed &seen);

// camera_write.cpp: the culling FOV and the direction written into the locked camera (game thread)
void updateWrites(const Observed &seen, const EyeViews &eyes, bool vrActive);
void writeCamera();

// memory_scan.cpp: the background search (its own thread)
bool startMemoryScan(std::uint32_t scanNumber);  // false when a search is running or the thread did not start
std::size_t takeScanResults(Candidates &out);    // the finished search's candidates, once (game thread)
void describeAddress(const void *location, char (&out)[kWhereChars]);

// stack_scan.cpp: the game thread's own stack and call chain (game thread)
void scanStack(const Observed &seen);

}  // namespace gamecam
