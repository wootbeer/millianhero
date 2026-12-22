// What runs when a version of the game starts, once its code is set up
// (GameEntry::on_init_callback, src/main/main.cpp), and once a frame.
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "recomp.h"

#include "bmh_recomp_hooks.h"
#include "bmh_versions.h"
#include "bmh_debug_log.h"

extern "C" void recomp_run_ui_callbacks(uint8_t* rdram, recomp_context* ctx);

namespace {
    uint64_t frames = 0;
}

bool bmh::debug_log_enabled() {
    static const bool enabled = [] {
        const char* value = std::getenv("BMH_DEBUG_LOG");
        return value != nullptr && value[0] != '\0' && value[0] != '0';
    }();
    return enabled;
}

void bmh::on_game_init(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    (void)ctx;
    frames = 0;
}

extern "C" void bmh_frame_swap(uint8_t* rdram, void* ctx) {
    recomp_run_ui_callbacks(rdram, static_cast<recomp_context*>(ctx));
    frames++;
    if (bmh::debug_log_enabled() && (frames <= 5 || frames % 300 == 0)) {
        std::printf("[BMH] frame %llu\n", (unsigned long long)frames);
        std::fflush(stdout);
    }
}
