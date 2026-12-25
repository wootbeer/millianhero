// Sync test (a step toward netplay): with BMH_SYNCTEST set to a file
// path, each game frame's RDRAM is hashed in 64 KB chunks and written there,
// and the frame step is fixed (two retraces, as at 30 frames a second); the
// runtime runs in its deterministic mode (src/main/main.cpp), so the PC's
// speed doesn't change what the game does. Two runs given the same
// input should write the same file; tools/sync_compare.py finds the first
// frame and the chunks where they differ.
//
// File: per frame, the frame number (u32), where the game is (u32), the
// retraces so far (u64, the runtime's deterministic count), then kChunks u64
// hashes.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "recomp.h"

#include "bmh_versions.h"
#include "ultramodern/ultramodern.hpp"
#include <vector>

namespace {
    constexpr uint32_t kRdramSize = 0x800000;
    constexpr uint32_t kChunkSize = 0x10000;
    constexpr uint32_t kChunks = kRdramSize / kChunkSize;

    FILE* sync_file = nullptr;
    bool checked = false;
    uint32_t frame = 0;
    uint8_t* bmh_sync_rdram = nullptr; // set at the first frame

    bool active() {
        if (!checked) {
            checked = true;
            const char* path = std::getenv("BMH_SYNCTEST");
            if (path != nullptr && path[0] != '\0') {
                sync_file = std::fopen(path, "wb");
                if (sync_file == nullptr) {
                    std::fprintf(stderr, "[BMH] sync test: can't write %s\n", path);
                }
            }
        }
        return sync_file != nullptr;
    }

    // The runtime keeps a host pointer in each OSThread (its context, 8
    // bytes), which differs from run to run; it's left out. The
    // runtime lists the game's threads (lib-patches/N64ModernRuntime/0006),
    // so this holds for either ROM.
    std::vector<uint32_t> thread_contexts;
    size_t threads_seen = 0;

    void update_thread_contexts() {
        std::vector<PTR(OSThread)> threads = ultramodern::created_threads();
        if (threads.size() != threads_seen) {
            threads_seen = threads.size();
            thread_contexts.clear();
            for (PTR(OSThread) t : threads) {
                const uint32_t context = (uint32_t)t + (uint32_t)offsetof(OSThread, context);
                thread_contexts.push_back(context);
                thread_contexts.push_back(context + 4);
            }
        }
    }

    bool is_thread_context(uint32_t addr) {
        for (uint32_t context : thread_contexts) {
            if (addr == context) {
                return true;
            }
        }
        return false;
    }

    // Left out too: what the renderer writes back into RDRAM on its own time,
    // which isn't the game's own state: the depth buffer (320 x 240 16-bit
    // values right below the framebuffers, in both versions) and the two
    // framebuffers (0x80200000 on). Hashing the depth buffer made a
    // one-frame false desync now and then.
    constexpr uint32_t kSkipped[][2] = {
        { 0x801DA800, 0x80200000 },
        { 0x80200000, 0x8024B000 },
    };

    // The audio heap (alHeapInit's base and size, kept by the game at boot):
    // the sequence and sound players' state, which the Sound tab's volumes
    // change (src/main/sound_volumes.cpp) and nothing in play reads. And the
    // audio thread's stack (its osCreateThread, USA 0x8000D7C4, Japan
    // 0x8000D5C4), where it works out the voices' volumes.
    uint32_t audio_heap[2] = { 0, 0 };
    uint32_t audio_stack[2] = { 0, 0 };

    void find_audio_heap(const uint8_t* rdram) {
        uint32_t at = 0;
        switch (bmh::running_version()) {
            case bmh::Version::US: at = 0x80052E98; audio_stack[0] = 0x80053408; break;
            case bmh::Version::JP: at = 0x80052D38; audio_stack[0] = 0x800532A8; break;
            case bmh::Version::EU: at = 0x80052EA8; audio_stack[0] = 0x80053418; break;
            default: return;
        }
        audio_stack[1] = audio_stack[0] + 0x2000;
        const uint32_t base = *reinterpret_cast<const uint32_t*>(rdram + (at - 0x80000000u));
        const uint32_t size = *reinterpret_cast<const uint32_t*>(rdram + (at + 4 - 0x80000000u));
        if (base >= 0x80000000u && base < 0x80800000u && size != 0 && size < 0x400000u) {
            audio_heap[0] = base;
            audio_heap[1] = base + size;
        }
    }

    bool is_skipped(uint32_t addr) {
        if ((addr >= audio_heap[0] && addr < audio_heap[1]) || (addr >= audio_stack[0] && addr < audio_stack[1])) {
            return true;
        }
        for (const auto& range : kSkipped) {
            if (addr >= range[0] && addr < range[1]) {
                return true;
            }
        }
        return false;
    }

    uint64_t hash_chunk(const uint8_t* p, uint32_t base) {
        update_thread_contexts();
        const uint64_t* w = reinterpret_cast<const uint64_t*>(p);
        uint64_t h = 0x9E3779B97F4A7C15ull;
        if (is_skipped(base) && is_skipped(base + kChunkSize - 1)) {
            return h;
        }
        for (uint32_t i = 0; i < kChunkSize / 8; i++) {
            uint64_t word = is_thread_context(base + i * 8) || is_skipped(base + i * 8) ? 0 : w[i];
            h = (h ^ word) * 0x100000001B3ull;
            h ^= h >> 29;
        }
        return h;
    }
}

// RDRAM's hash, the threads' host pointers left out, once the RSP tasks and
// display lists still running are done (netplay's check that both games are
// the same, src/main/netplay.cpp).
extern "C" uint64_t bmh_sync_rdram_hash(void) {
    if (bmh_sync_rdram == nullptr) {
        return 0; // before the first frame
    }
    ultramodern::wait_for_deterministic_tasks();
    find_audio_heap(bmh_sync_rdram);
    uint64_t h = 0;
    for (uint32_t i = 0; i < kChunks; i++) {
        h = (h ^ hash_chunk(bmh_sync_rdram + i * kChunkSize, 0x80000000u + i * kChunkSize)) * 0x100000001B3ull;
    }
    return h;
}

// Where the game is, for netplay's log of a desync: player 1's object
// (0x80154150 in either ROM), its first word and its action.
namespace {
    constexpr uint32_t kPlayerObject = 0x80154150;

    uint32_t rdram_word(uint32_t addr) {
        return *reinterpret_cast<const uint32_t*>(bmh_sync_rdram + (addr - 0x80000000u));
    }
}

extern "C" uint32_t bmh_sync_place(void) {
    if (bmh_sync_rdram == nullptr) {
        return 0;
    }
    return (rdram_word(kPlayerObject) & 0xFFFF) | ((rdram_word(kPlayerObject + 0xA4) & 0xFFFF) << 16);
}

extern "C" int bmh_sync_test_active(void) {
    return active() ? 1 : 0;
}

// Each frame, as it swaps (bmh_frame_swap, src/game/game_init.cpp).
extern "C" void bmh_sync_frame(uint8_t* rdram) {
    bmh_sync_rdram = rdram;
    if (!active()) {
        return;
    }
    // The RSP tasks and display lists still running write RDRAM from other
    // threads; hashed while they run, their buffers would differ by timing
    // alone. (The game sees them finish only at its next idle point anyway.)
    ultramodern::wait_for_deterministic_tasks();
    uint32_t header[2] = { frame++, bmh_sync_place() };
    uint64_t retraces = ultramodern::deterministic_vi_count();
    std::fwrite(header, sizeof(header), 1, sync_file);
    std::fwrite(&retraces, sizeof(retraces), 1, sync_file);
    find_audio_heap(rdram);
    uint64_t hashes[kChunks];
    for (uint32_t i = 0; i < kChunks; i++) {
        hashes[i] = hash_chunk(rdram + i * kChunkSize, 0x80000000u + i * kChunkSize);
    }
    std::fwrite(hashes, sizeof(hashes), 1, sync_file);
    if ((frame & 63) == 0) {
        std::fflush(sync_file);
    }
    // BMH_SYNCDUMP=N,M,...: the whole of RDRAM at those frames, to the
    // sync file's path + ".<frame>", to see which words differ.
    static const char* dumps = std::getenv("BMH_SYNCDUMP");
    if (dumps != nullptr) {
        for (const char* p = dumps; *p != '\0';) {
            char* end = nullptr;
            unsigned long n = std::strtoul(p, &end, 10);
            if (end == p) {
                break;
            }
            if (n + 1 == frame) {
                char name[1024];
                std::snprintf(name, sizeof(name), "%s.%lu", std::getenv("BMH_SYNCTEST"), n);
                if (FILE* f = std::fopen(name, "wb")) {
                    std::fwrite(rdram, 1, kRdramSize, f);
                    std::fclose(f);
                }
            }
            p = *end == ',' ? end + 1 : end;
        }
    }
}
