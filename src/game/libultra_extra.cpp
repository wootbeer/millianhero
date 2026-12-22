// libultra functions the game reaches that the runtime has no version of
// (N64Recomp skips them by name, as library code, so the recompiled game calls
// <name>_recomp). See STATUS.md, round 1.
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "recomp.h"
#include "ultramodern/error_handling.hpp"

#include "bmh_config.h"

// float -> unsigned 64-bit, a compiler helper: the argument in $f12, the
// result in $v0 (high word) and $v1 (low word). Like the runtime's __f_to_ll.
extern "C" void __f_to_ull_recomp(uint8_t* rdram, recomp_context* ctx) {
    const float value = ctx->f12.fl;
    uint64_t ret;
    if (value >= 9223372036854775808.0f) {
        ret = (uint64_t)(int64_t)(value - 9223372036854775808.0f) + 0x8000000000000000ull;
    }
    else {
        ret = (uint64_t)(int64_t)value;
    }
    ctx->r2 = (int32_t)(ret >> 32);
    ctx->r3 = (int32_t)(ret >> 0);
}

// osPfsIsPlug(OSMesgQueue* mq, u8* pattern): which controllers have a pak
// plugged in, as bits in *pattern; returns 0. Port 1 has one when the Rumble
// Pak option is on (General tab), as the runtime's osMotorInit sees it.
extern "C" void osPfsIsPlug_recomp(uint8_t* rdram, recomp_context* ctx) {
    const uint8_t pattern = bmh::config::get_rumble_pak() ? 1 : 0;
    MEM_B(0, ctx->r5) = pattern;
    ctx->r2 = 0;
}

// Controller pak and 64DD internals, linked into the game but only called from
// other library code that doesn't run here (the runtime replaces the pak and
// thread functions the game calls). They link to a clear error instead.
#define BMH_UNSUPPORTED(name)                                                       \
    extern "C" void name##_recomp(uint8_t* rdram, recomp_context* ctx) {           \
        (void)rdram;                                                                \
        (void)ctx;                                                                  \
        ultramodern::error_handling::message_box("The game called " #name          \
            ", a libultra function this port doesn't support.");                    \
        ULTRAMODERN_QUICK_EXIT();                                                   \
    }

BMH_UNSUPPORTED(__osContRamRead)
BMH_UNSUPPORTED(__osContRamWrite)
BMH_UNSUPPORTED(__osPfsSelectBank)
BMH_UNSUPPORTED(__osLeoResume)
