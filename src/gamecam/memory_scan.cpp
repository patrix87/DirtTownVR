// memory_scan.cpp - the background search of the game's memory for its camera struct.
#include "gamecam_internal.h"
#include <algorithm>
#include <atomic>
#include <cinttypes>
#include <cstdio>

namespace gamecam {
namespace {

constexpr std::size_t kChunkBytes = std::size_t{1} << 20;  // read 1 MiB at a time
// The camera moves while the search runs (20 m/s is 0.3 m per frame at 60 Hz), so each chunk is compared with the
// newest observed position, with this much slack.
constexpr double kScanToleranceM = 1.0;
constexpr std::uint64_t kMaxScanBytes = std::uint64_t{16} << 30;  // a guard against huge mappings
constexpr std::uintptr_t kLowestAddress = 0x10000;                // below this Windows maps nothing
constexpr DWORD kWritable = PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
// Guard pages fault when read; uncached and write-combined memory (the GPU upload heaps) is very slow to read.
constexpr DWORD kSkipped = PAGE_GUARD | PAGE_NOCACHE | PAGE_WRITECOMBINE;
constexpr std::uint64_t kBytesPerMiB = std::uint64_t{1} << 20;
constexpr std::size_t kSkipCount = 3;  // this module, the read buffer, this thread's stack

using Bytes = const unsigned char *;

struct ScanState {
    SRWLOCK lock = SRWLOCK_INIT;
    std::atomic<bool> running{false};
    std::uint32_t number = 0;
    Candidates results{};
    std::size_t resultCount = 0;
    bool resultsReady = false;
};

ScanState &scanState() {
    static ScanState state;
    return state;
}

const void *allocationBase(const void *location) {
    MEMORY_BASIC_INFORMATION info{};
    if (VirtualQuery(location, &info, sizeof info) != sizeof info) {
        return nullptr;
    }
    return info.AllocationBase;
}

bool scannable(const MEMORY_BASIC_INFORMATION &info) {
    return info.State == MEM_COMMIT && (info.Protect & kWritable) != 0 && (info.Protect & kSkipped) == 0;
}

std::uintptr_t addressOf(const void *location) {
    return reinterpret_cast<std::uintptr_t>(location);
}

// One search over the address space. The mod's own copies of the camera (this module's data, the read buffer, this
// thread's stack) are skipped, or they would match themselves.
class Scan {
  public:
    Scan(unsigned char *buffer, const std::array<const void *, kSkipCount> &skip) : buffer_(buffer), skip_(skip) {}

    void run() {
        MEMORY_BASIC_INFORMATION info{};
        // NOLINTNEXTLINE(performance-no-int-to-ptr): the walk over the address space has to start at an address
        auto address = reinterpret_cast<Bytes>(kLowestAddress);
        while (bytes_ < kMaxScanBytes && VirtualQuery(address, &info, sizeof info) == sizeof info) {
            const auto base = static_cast<Bytes>(info.BaseAddress);
            if (scannable(info) && !skipped(info.AllocationBase)) {
                region(base, info.RegionSize);
            }
            const Bytes next = base + info.RegionSize;
            if (next <= address) {
                break;
            }
            address = next;
        }
    }

    std::uint64_t bytes() const {
        return bytes_;
    }

    std::uint32_t regions() const {
        return regions_;
    }

    std::size_t count() const {
        return count_;
    }

    const Candidates &found() const {
        return found_;
    }

  private:
    bool skipped(const void *allocation) const {
        return std::any_of(skip_.begin(), skip_.end(),
                           [allocation](const void *other) { return other != nullptr && other == allocation; });
    }

    // Reads the region in chunks that overlap by one struct, so a struct across a chunk boundary is still found; a
    // match in the overlap is left to the next chunk.
    void region(Bytes base, std::size_t size) {
        regions_++;
        for (std::size_t offset = 0; offset < size && count_ < found_.size(); offset += kChunkBytes) {
            const std::size_t want = std::min(kChunkBytes + sizeof(CameraStruct), size - offset);
            SIZE_T got = 0;
            if (ReadProcessMemory(GetCurrentProcess(), base + offset, buffer_, want, &got) == FALSE) {
                continue;
            }
            bytes_ += got;
            Offsets hits{};
            const std::size_t hitCount = findCandidates(buffer_, got, latestObserved(), kScanToleranceM, hits);
            for (std::size_t i = 0; i < hitCount && count_ < found_.size(); i++) {
                if (hits[i] < kChunkBytes) {
                    record(base + offset + hits[i], readStruct(buffer_ + hits[i]));
                }
            }
        }
    }

    void record(Bytes location, const CameraStruct &cam) {
        Candidate &slot = found_[count_];
        slot = Candidate{};
        slot.location = location;
        slot.last = cam;
        describeAddress(location, slot.where);
        count_++;
    }

    unsigned char *buffer_;
    std::array<const void *, kSkipCount> skip_;
    Candidates found_{};
    std::size_t count_ = 0;
    std::uint64_t bytes_ = 0;
    std::uint32_t regions_ = 0;
};

void logResults(std::uint32_t number, const Scan &scan, ULONGLONG elapsedMs) {
    logLine("gamecam: memory search %" PRIu32 ": %" PRIu64 " MiB in %" PRIu32 " regions, %llu ms, %zu candidate(s)",
            number, scan.bytes() / kBytesPerMiB, scan.regions(), elapsedMs, scan.count());
    const Observed seen = latestObserved();
    for (std::size_t i = 0; i < scan.count(); i++) {
        const Candidate &cand = scan.found()[i];
        logLine("gamecam:   0x%" PRIxPTR " %s: yaw %.4f pitch %.4f fov %.2f near %.3f far %.1f %s (game yaw %.4f "
                "pitch %.4f fovY %.2f)",
                addressOf(cand.location), cand.where, cand.last.yaw, cand.last.pitch, cand.last.fov, cand.last.nearZ,
                cand.last.farZ, plausible(cand.last) ? "camera-like" : "not camera-like", seen.yawRad, seen.pitchRad,
                seen.fovYDeg);
    }
}

void publish(const Scan &scan) {
    ScanState &state = scanState();
    AcquireSRWLockExclusive(&state.lock);
    state.results = scan.found();
    state.resultCount = scan.count();
    state.resultsReady = true;
    ReleaseSRWLockExclusive(&state.lock);
}

DWORD WINAPI scanThread(LPVOID /*unused*/) {
    ScanState &state = scanState();
    auto *buffer = static_cast<unsigned char *>(
        VirtualAlloc(nullptr, kChunkBytes + sizeof(CameraStruct), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (buffer == nullptr) {
        logLine("gamecam: memory search skipped, no buffer (error %lu)", GetLastError());
        state.running = false;
        return 0;
    }
    const int stackMarker = 0;
    const std::array<const void *, kSkipCount> skip = {allocationBase(&state), allocationBase(buffer),
                                                       allocationBase(&stackMarker)};
    const ULONGLONG start = GetTickCount64();
    Scan scan(buffer, skip);
    scan.run();
    logResults(state.number, scan, GetTickCount64() - start);
    publish(scan);
    if (VirtualFree(buffer, 0, MEM_RELEASE) == FALSE) {
        logLine("gamecam: search buffer not freed (error %lu)", GetLastError());
    }
    state.running = false;
    return 0;
}

}  // namespace

bool startMemoryScan(std::uint32_t scanNumber) {
    ScanState &state = scanState();
    if (state.running.exchange(true)) {
        return false;
    }
    state.number = scanNumber;
    HANDLE thread = CreateThread(nullptr, 0, scanThread, nullptr, 0, nullptr);
    if (thread == nullptr) {
        logLine("gamecam: memory search thread did not start (error %lu)", GetLastError());
        state.running = false;
        return false;
    }
    CloseHandle(thread);
    return true;
}

std::size_t takeScanResults(Candidates &out) {
    ScanState &state = scanState();
    std::size_t count = 0;
    AcquireSRWLockExclusive(&state.lock);
    if (state.resultsReady) {
        out = state.results;
        count = state.resultCount;
        state.resultsReady = false;
    }
    ReleaseSRWLockExclusive(&state.lock);
    return count;
}

void describeAddress(const void *location, char (&out)[kWhereChars]) {
    out[0] = 0;
    HMODULE module = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCWSTR>(location), &module) != FALSE) {
        char path[MAX_PATH] = {};
        GetModuleFileNameA(module, path, MAX_PATH);
        const char *slash = std::strrchr(path, '\\');
        if (std::snprintf(out, sizeof out, "%s+0x%" PRIxPTR, slash != nullptr ? slash + 1 : path,
                          addressOf(location) - addressOf(module)) < 0) {
            out[0] = 0;
        }
        return;
    }
    MEMORY_BASIC_INFORMATION info{};
    if (VirtualQuery(location, &info, sizeof info) != sizeof info) {
        return;
    }
    if (std::snprintf(out, sizeof out, "%s allocation 0x%" PRIxPTR "+0x%" PRIxPTR,
                      info.Type == MEM_MAPPED ? "mapped" : "private", addressOf(info.AllocationBase),
                      addressOf(location) - addressOf(info.AllocationBase)) < 0) {
        out[0] = 0;
    }
}

}  // namespace gamecam
