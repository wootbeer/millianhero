// What runs when a version of the game starts, once its code is set up
// (GameEntry::on_init_callback, src/main/main.cpp), and once a frame.
#include <atomic>
#include <mutex>
#include <unordered_map>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "recomp.h"

#include "bmh_config.h"
#include "ultramodern/ultramodern.hpp"

#include "bmh_recomp_hooks.h"
#include "bmh_versions.h"
#include "bmh_debug_log.h"
#include "bmh_cheats.h"

extern "C" void recomp_run_ui_callbacks(uint8_t* rdram, recomp_context* ctx);

namespace {
    // Read by the input callback too.
    std::atomic<uint64_t> frames{0};
}

bool bmh::debug_log_enabled() {
    static const bool enabled = [] {
        const char* value = std::getenv("BMH_DEBUG_LOG");
        return value != nullptr && value[0] != '\0' && value[0] != '0';
    }();
    return enabled;
}

uint64_t bmh::frame_count() {
    return frames;
}

namespace {
    // The scripts' clock, in milliseconds: the wall clock, or in the
    // runtime's deterministic mode (netplay, the sync test) the game's own
    // retraces, so a script plays out the same however fast the game runs.
    uint64_t debug_ms() {
        if (ultramodern::is_deterministic()) {
            return ultramodern::deterministic_vi_count() * 1000 / ultramodern::get_vi_rate();
        }
        static const auto zero = std::chrono::steady_clock::now();
        return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - zero).count();
    }
    std::mutex segment_times_mutex;
    std::unordered_map<uint32_t, uint64_t> segment_times;
}

void bmh::debug_input_segment_loaded(uint32_t rom) {
    std::lock_guard lock(segment_times_mutex);
    segment_times[rom] = debug_ms();
}

uint16_t bmh::debug_input(int port, float* x, float* y) {
    struct Press { uint32_t rom; uint64_t start, length; uint16_t buttons; int x, y; };
    auto parse = [](const char* text) {
        std::vector<Press> ret;
        while (text != nullptr && *text != '\0') {
            Press p{};
            unsigned int rom = 0, buttons = 0;
            unsigned long long start = 0, length = 0;
            const char* times = text;
            const char* at = std::strchr(text, '@');
            const char* end = std::strchr(text, ';');
            if (at != nullptr && (end == nullptr || at < end)) {
                std::sscanf(text, "%x", &rom);
                times = at + 1;
            }
            if (std::sscanf(times, "%llu:%x:%llu:%d:%d", &start, &buttons, &length, &p.x, &p.y) >= 3) {
                p.rom = rom;
                p.start = start;
                p.length = length;
                p.buttons = (uint16_t)buttons;
                ret.push_back(p);
            }
            text = (end != nullptr) ? end + 1 : nullptr;
        }
        return ret;
    };
    static const std::vector<Press> scripts[2] = { parse(std::getenv("BMH_DEBUG_INPUT")), parse(std::getenv("BMH_DEBUG_INPUT2")) };
    if (port < 0 || port > 1) {
        return 0;
    }
    const std::vector<Press>& script = scripts[port];
    if (script.empty()) {
        return 0;
    }
    static const uint64_t started = debug_ms();
    const uint64_t now = debug_ms();
    uint16_t ret = 0;
    std::lock_guard lock(segment_times_mutex);
    for (const Press& p : script) {
        uint64_t from = started;
        if (p.rom != 0) {
            auto found = segment_times.find(p.rom);
            if (found == segment_times.end()) {
                continue;
            }
            from = found->second;
        }
        const uint64_t ms = now - from;
        if (ms >= p.start && ms < p.start + p.length) {
            ret |= p.buttons;
            if (p.x != 0 || p.y != 0) {
                *x = p.x / 100.0f;
                *y = p.y / 100.0f;
            }
        }
    }
    return ret;
}

void bmh::on_game_init(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    (void)ctx;
    frames = 0;
}

extern "C" void bmh_sync_frame(uint8_t* rdram); // src/game/sync_test.cpp

extern "C" void bmh_frame_swap(uint8_t* rdram, void* ctx) {
    bmh_sync_frame(rdram);
    recomp_run_ui_callbacks(rdram, static_cast<recomp_context*>(ctx));
    bmh::cheats::on_frame(rdram);
    bmh::config::update_sound_volumes(rdram, static_cast<recomp_context*>(ctx));
    frames++;
    if (bmh::debug_log_enabled() && (frames <= 5 || frames % 300 == 0)) {
        std::printf("[BMH] frame %llu\n", (unsigned long long)frames.load());
        std::fflush(stdout);
    }
}
