// Co-op: a second Bomberman. The game has one player (gObjects[0], updated
// by the player update the toml hooks around); a second one runs the same
// update with its own state swapped in.
//
// For now only the probe that finds that state: BMH_DEBUG_PLAYER_WRITES=1
// compares RDRAM before and after each player update and prints, now and
// then, the ranges the update changed (outside its stack).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "recomp.h"

#include "bmh_recomp_hooks.h"

namespace {
    constexpr size_t kRdram = 0x400000;

    bool probe_enabled() {
        static const bool enabled = [] {
            const char* v = std::getenv("BMH_DEBUG_PLAYER_WRITES");
            return v != nullptr && v[0] != '\0' && v[0] != '0';
        }();
        return enabled;
    }

    std::vector<uint8_t> before;
    std::vector<uint32_t> changed_count;
    uint64_t updates = 0;

    void print_ranges() {
        std::printf("[BMH COOP] after %llu player updates, changed RDRAM (address: bytes, updates):\n", (unsigned long long)updates);
        size_t i = 0;
        while (i < kRdram) {
            if (changed_count[i] == 0) {
                i++;
                continue;
            }
            size_t end = i;
            uint32_t most = 0;
            // Merge ranges less than 16 bytes apart.
            for (size_t j = i; j < kRdram && j < end + 16; j++) {
                if (changed_count[j] != 0) {
                    end = j;
                    if (changed_count[j] > most) {
                        most = changed_count[j];
                    }
                }
            }
            std::printf("  0x%08zX: 0x%zX, %u\n", 0x80000000 + i, end - i + 1, most);
            i = end + 1;
        }
        std::fflush(stdout);
    }
}

extern "C" void bmh_coop_before_player(uint8_t* rdram, void* ctx) {
    (void)ctx;
    if (!probe_enabled()) {
        return;
    }
    before.assign(rdram, rdram + kRdram);
}

extern "C" void bmh_coop_after_player(uint8_t* rdram, void* ctx) {
    if (!probe_enabled() || before.empty()) {
        return;
    }
    if (changed_count.empty()) {
        changed_count.assign(kRdram, 0);
    }
    // The player update's stack frames are below the caller's sp.
    const uint32_t sp = (uint32_t)static_cast<recomp_context*>(ctx)->r29 - 0x80000000u;
    for (size_t i = 0; i < kRdram; i += 8) {
        if (std::memcmp(&before[i], &rdram[i], 8) == 0) {
            continue;
        }
        for (size_t j = i; j < i + 8; j++) {
            if (before[j] != rdram[j] && !(j < sp && j + 0x4000 >= sp)) {
                // RDRAM is byte-swapped in words: report the game's address.
                changed_count[j ^ 3]++;
            }
        }
    }
    updates++;
    if (updates % 600 == 0) {
        print_ranges();
    }
}
