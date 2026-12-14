// call_chain.cpp - the game functions on the call chain of the camera upload: the candidates for the renderer.
#include "gamecam_internal.h"
#include <cinttypes>

namespace gamecam {
namespace {

constexpr DWORD kMaxFrames = 32;  // the camera upload sits about a dozen calls below the game's main loop
// The renderer was two game functions above the camera upload in build 27366926 (game+0xc5b4a0 above game+0xc3f950);
// a few more cover a game update that moves it.
constexpr std::size_t kMaxDepth = 5;

bool alreadyIn(const CallChain &chain, std::size_t count, std::uint32_t begin) {
    for (std::size_t i = 0; i < count; i++) {
        if (chain[i].begin == begin) {
            return true;
        }
    }
    return false;
}

}  // namespace

std::size_t gameCallChain(CallChain &out) {
    const ImageInfo image = gameImage();
    void *frames[kMaxFrames] = {};
    const USHORT frameCount = CaptureStackBackTrace(0, kMaxFrames, frames, nullptr);
    std::size_t count = 0;
    for (USHORT i = 0; i < frameCount && count < kMaxDepth && count < out.size(); i++) {
        const auto address = reinterpret_cast<std::uintptr_t>(frames[i]);
        if (address < image.base || address >= image.base + image.size) {
            continue;
        }
        DWORD64 imageBase = 0;
        const RUNTIME_FUNCTION *function = RtlLookupFunctionEntry(address, &imageBase, nullptr);
        if (function == nullptr || alreadyIn(out, count, function->BeginAddress)) {
            continue;
        }
        out[count] = GameFunction{function->BeginAddress, function->EndAddress - function->BeginAddress};
        logLine("gamecam:   call chain %zu: game+0x%" PRIxPTR " in function game+0x%lx (%" PRIu32 " bytes)", count,
                address - image.base, function->BeginAddress, out[count].size);
        count++;
    }
    return count;
}

}  // namespace gamecam
