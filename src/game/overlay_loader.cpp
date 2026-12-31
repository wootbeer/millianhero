// Registers code segments with the runtime when the game loads them.
//
// The game's loader (us_func_8000068C, jp_func_80000670: rom, ram, size;
// tools/segments.py) copies from ROM in 0x4000-byte DMAs. The runtime
// registers a code section's functions (for indirect calls and calls between
// segments) only when one DMA covers the whole section, so most segments would
// never be registered. The hook in bmh.<version>.toml calls this once the copy
// is done instead.
//
// The same loader copies data (graphics, tables); load_overlays only registers
// what is a code section of the running version, so those calls change nothing.
#include <cstdint>
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <utility>
#include <atomic>

#include "recomp.h"

#include "ultramodern/ultra64.h"
#include "ultramodern/ultramodern.hpp"

#include "bmh_intro_scenery.h"
#include "bmh_english_text.h"

#include "bmh_recomp_hooks.h"
#include "bmh_scene_look.h"
#include "bmh_coop.h"
#include "bmh_debug_log.h"
#if defined(__ANDROID__)
#include "bmh_android.h"
#endif

// Recomp: lib/rt64/src/hle/rt64_present.h, src/main/main.cpp: for bmh_present.log.
namespace RT64 { extern std::atomic<int64_t> GameInputTime; }
namespace bmh { extern std::atomic<int64_t> input_read_time; }

extern "C" void load_overlays(uint32_t rom, int32_t ram_addr, uint32_t size);
extern "C" void unload_overlays(int32_t ram_addr, uint32_t size);
extern "C" void unload_overlapping_overlays(int32_t ram_addr, uint32_t size);

namespace {
    bool startup_cleanup_done = false;
}

namespace {
    // Frames the game has built (bmh_frame_built), against those handed to the renderer.
    uint32_t frames_built = 0;

    // The game's main queue (the same in every version), 8 messages: the scheduler tells it of every
    // retrace and every frame done.
    constexpr int32_t main_queue = (int32_t)0x8016E0B8u;
    constexpr int message_retrace = 1;

    // The scheduler waits for room in the main queue to say a frame is done, before it hands over
    // the next. While the main thread is held here nothing empties the queue: with it full, a
    // retrace is dropped, as the console does with one that finds it full.
    void make_room(uint8_t* rdram) {
        OSMesgQueue* mq = TO_PTR(OSMesgQueue, main_queue);
        if (mq->msgCount <= 0 || mq->validCount < mq->msgCount) {
            return;
        }
        OSMesg* messages = TO_PTR(OSMesg, mq->msg);
        for (int i = 0; i < mq->validCount; i++) {
            OSMesg& entry = messages[(mq->first + i) % mq->msgCount];
            if (MEM_H(0, (gpr)(int32_t)entry) == message_retrace) {
                std::swap(entry, messages[mq->first]);
                osRecvMesg(PASS_RDRAM main_queue, NULLPTR, OS_MESG_NOBLOCK);
                return;
            }
        }
    }
}

extern "C" void yield_self_1ms(uint8_t* rdram);

extern "C" void bmh_frame_built(uint8_t* rdram) {
    bmh::widen_intro_scenery(rdram);
    bmh::update_glow(rdram);
    frames_built++;
#if defined(__ANDROID__)
    bmh::android::perf_frame();
#endif
}

// One picture per update of the game (bmh.*.toml, "One picture per update"). Decided from the game's
// own state alone, so both players' games do the same in netplay.
namespace {
    constexpr gpr updates_on = (gpr)(int32_t)0x8016E0A0u;     // s32: the loop updates the game
    constexpr gpr update_divider = (gpr)(int32_t)0x8016527Cu; // s32: retraces per update, 2
    constexpr gpr update_counter = (gpr)(int32_t)0x80165284u; // s32: 0 when the next retrace updates
    constexpr gpr first_pictures = (gpr)(int32_t)0x80165254u; // s32: not 0 for a scene's first, blank ones
    bool updated = true; // since the last picture sent
    bool sent = true;
    int pictures = 0;
    int sent_pictures = 0;
}

// Each retrace, after the game's update (if it was time for one) and before its drawing.
extern "C" void bmh_retrace(uint8_t* rdram) {
    bmh::coop::count_blinks(rdram, sent);
    if (MEM_W(0, updates_on) == 0 || MEM_W(0, first_pictures) != 0 ||
        MEM_W(0, update_divider) <= 1 || MEM_W(0, update_counter) == 1) {
        updated = true;
    }
}

// The picture is drawn: whether to send it. One held up by a slow renderer goes at the next retrace.
extern "C" int bmh_send_picture(void) {
    sent = updated;
    if (sent) {
        RT64::GameInputTime = bmh::input_read_time.load();
    }
    updated = false;
    pictures++;
    sent_pictures += sent ? 1 : 0;
    return sent ? 1 : 0;
}

// The game's scheduler thread, for its picture to be started right away (bmh.*.toml, "Input lag").
namespace {
    constexpr int32_t scheduler_retrace = 0x29A;     // its messages: 0x29A to 0x29D
    constexpr int32_t scheduler_new_picture = 0x29E; // ours
    bool starting_picture = false;                   // only the scheduler's thread changes or reads it
}

// `task_queue` is at 0x78 in the scheduler's struct, and the queue of its messages at 0x40. With no room there
// the picture is started at the next retrace, as it was.
extern "C" void bmh_picture_queued(uint8_t* rdram, int32_t task_queue) {
    osSendMesg(PASS_RDRAM task_queue - 0x78 + 0x40, (OSMesg)scheduler_new_picture, OS_MESG_NOBLOCK);
}

extern "C" int32_t bmh_scheduler_message(int32_t message) {
    starting_picture = message == scheduler_new_picture;
    return starting_picture ? scheduler_retrace : message;
}

extern "C" int bmh_starting_picture(void) {
    return starting_picture ? 1 : 0;
}

// Pictures drawn so far, sent or not.
extern "C" int bmh_picture_number(void) {
    return pictures;
}

// While a picture is drawn: its number among those sent, or 0 if it won't be.
extern "C" int bmh_next_sent_picture(void) {
    return updated ? sent_pictures + 1 : 0;
}

extern "C" int bmh_picture_sent(void) {
    return sent ? 1 : 0;
}

// The game's scene loop (us_func_80000964, jp_func_800008C0) as it checks its countdown: 0 ends it.
// `frames` is 2 at the end of a scene, plus the frames not done yet: with any, the loop goes on
// for the next message (a retrace, or a frame done) instead of leaving it to the next scene.
extern "C" int32_t bmh_scene_countdown(int32_t countdown, int32_t frames) {
    static int held = 0;
    // Messages; a frame that never ends (none is known) mustn't hold the game forever.
    constexpr int max_held = 600;
    if (countdown != 0 || frames <= 2 || held >= max_held) {
        held = 0;
        return countdown;
    }
    held++;
    return 1;
}

// The game loads a stage's files over the last one's without waiting for the frames still to be
// drawn: on the console they had been read by then. Here the renderer can be behind (a slow frame,
// shaders being made), and it read the new file's bytes as drawing commands: a crash as a stage
// started. So first the frames the game's scheduler still holds are handed over, then the
// renderer reads them to the end. The first part depends only on the game's own state, so both
// players' games do the same in netplay.
extern "C" void bmh_before_load(uint8_t* rdram) {
    // A frame that's never handed over (none is known) mustn't hold the game forever.
    constexpr int max_yields = 1000;
    for (int i = 0; i < max_yields && (int32_t)(frames_built - ultramodern::submitted_display_lists()) > 0; i++) {
        ultramodern::wait_for_display_lists();
        make_room(rdram);
        yield_self_1ms(rdram);
    }
    frames_built = ultramodern::submitted_display_lists();
    ultramodern::wait_for_display_lists();
}

extern "C" void bmh_segment_loaded(uint8_t* rdram, uint32_t rom, int32_t ram, uint32_t size) {
    if (bmh::debug_log_enabled()) {
        std::printf("[BMH] load ROM 0x%06X -> 0x%08X, 0x%X bytes\n", rom, (uint32_t)ram, size);
        std::fflush(stdout);
    }
    bmh::debug_input_segment_loaded(rom);
    bmh::english_text::segment_loaded(rdram, rom, (uint32_t)ram, size);
    if (!startup_cleanup_done) {
        // The runtime starts the game by registering every section in the
        // first MB of ROM as if it were loaded right after the boot segment
        // (librecomp init()), which puts the game segment and the first
        // overlays at addresses they never run from. Drop those before the
        // game loads anything real, or a later unload that only partly covers
        // one is fatal. The boot segment's code ends before 0x80048000 in
        // every version (USA 0x80047F54, Japan 0x80047E04, Europe 0x80047F64), and the game
        // segment is put right after the boot segment's data.
        constexpr int32_t boot_text_end = (int32_t)0x80048000u;
        unload_overlays(boot_text_end, 0x80800000u - 0x80048000u);
        startup_cleanup_done = true;
    }

    // What this copy overwrites is gone: every code section it touches is
    // unloaded, whole (N64ModernRuntime 0008). Only those: an area can hold
    // a segment's code and, beside it, another load (the intro's code at
    // 0x80330000 and its data at 0x8033C000), and unloading the whole area
    // dropped the code still running.
    unload_overlapping_overlays(ram, size);
    load_overlays(rom, ram, size);
}
