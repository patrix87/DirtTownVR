// stack_scan.cpp - the camera struct on the game thread's stack, and the game functions that lead to the camera block.
#include "gamecam_internal.h"
#include <cinttypes>

namespace gamecam {
namespace {

constexpr double kStackToleranceM = 0.05;  // same frame as the block: only rounding to float apart
constexpr DWORD kMaxFrames = 32;           // the camera upload sits about a dozen calls below the game's main loop

using Bytes = const unsigned char *;

std::uintptr_t addressOf(const void *location) {
    return reinterpret_cast<std::uintptr_t>(location);
}

// Where on the stack (offset from the stack pointer) a return address is stored, or 0 when it is not found. The search
// starts at `from`, past the copy of the call chain the caller holds.
std::size_t returnSlot(Bytes stackPointer, std::size_t stackBytes, std::size_t from, const void *returnAddress) {
    for (std::size_t offset = from; offset + sizeof(void *) <= stackBytes; offset += sizeof(void *)) {
        const void *value = nullptr;
        std::memcpy(static_cast<void *>(&value), stackPointer + offset, sizeof value);
        if (value == returnAddress) {
            return offset;
        }
    }
    return 0;
}

// The game functions on the call chain of the camera upload: the return address and the start of each function, as
// offsets in the game's executable, and where the return address sits on the stack. The candidates' stack offsets
// then tell which function's frame holds the camera struct.
void logCallChain(Bytes stackPointer, std::size_t stackBytes) {
    const ImageInfo image = gameImage();
    void *frames[kMaxFrames] = {};
    const USHORT count = CaptureStackBackTrace(0, kMaxFrames, frames, nullptr);
    // The array is in this frame, above the stack pointer the caller measured when this function is inlined.
    const auto framesEnd = reinterpret_cast<Bytes>(&frames[kMaxFrames - 1] + 1);
    const std::size_t pastFrames =
        framesEnd > stackPointer ? static_cast<std::size_t>(framesEnd - stackPointer) : std::size_t{0};
    for (USHORT i = 0; i < count; i++) {
        const std::uintptr_t address = addressOf(frames[i]);
        if (address < image.base || address >= image.base + image.size) {
            continue;
        }
        DWORD64 imageBase = 0;
        const RUNTIME_FUNCTION *function = RtlLookupFunctionEntry(address, &imageBase, nullptr);
        const DWORD begin = function != nullptr ? function->BeginAddress : 0;
        logLine("gamecam:   call %u: game+0x%" PRIxPTR " in function game+0x%lx, return slot sp+0x%zx", i,
                address - image.base, begin, returnSlot(stackPointer, stackBytes, pastFrames, frames[i]));
    }
}

}  // namespace

void scanStack(const Observed &seen) {
    ULONG_PTR low = 0;
    ULONG_PTR high = 0;
    GetCurrentThreadStackLimits(&low, &high);
    const int marker = 0;
    auto stackPointer = reinterpret_cast<Bytes>(&marker);
    stackPointer += (kStructAlign - addressOf(stackPointer) % kStructAlign) % kStructAlign;
    if (addressOf(stackPointer) < low || addressOf(stackPointer) >= high) {
        return;
    }
    const std::size_t stackBytes = high - addressOf(stackPointer);
    Offsets hits{};
    const std::size_t hitCount = findCandidates(stackPointer, stackBytes, seen, kStackToleranceM, hits);
    logLine("gamecam: stack search at frame %" PRIu64 " (camera mode %d, %s): %zu match(es)", seen.frame,
            seen.cameraMode, seen.inVehicle ? "in a vehicle" : "on foot", hitCount);
    for (std::size_t i = 0; i < hitCount; i++) {
        const Bytes location = stackPointer + hits[i];
        if (static_cast<const void *>(location) == static_cast<const void *>(&seen)) {
            continue;  // the mod's own copy of the observed camera
        }
        const CameraStruct cam = readStruct(location);
        logLine("gamecam:   struct at sp+0x%zx: yaw %.4f pitch %.4f fov %.2f near %.3f far %.1f %s (game yaw %.4f "
                "pitch %.4f fovY %.2f)",
                hits[i], cam.yaw, cam.pitch, cam.fov, cam.nearZ, cam.farZ,
                plausible(cam) ? "camera-like" : "not camera-like", seen.yawRad, seen.pitchRad, seen.fovYDeg);
    }
    logCallChain(stackPointer, stackBytes);
}

}  // namespace gamecam
