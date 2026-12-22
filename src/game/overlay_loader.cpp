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

#include "recomp.h"

#include "bmh_english_text.h"

#include "bmh_recomp_hooks.h"
#include "bmh_debug_log.h"

extern "C" void load_overlays(uint32_t rom, int32_t ram_addr, uint32_t size);
extern "C" void unload_overlays(int32_t ram_addr, uint32_t size);
extern "C" void unload_overlapping_overlays(int32_t ram_addr, uint32_t size);

namespace {
    bool startup_cleanup_done = false;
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
        // every version (USA 0x80047F54, Japan 0x80047E04), and the game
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
