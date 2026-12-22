#ifndef BMH_RECOMP_HOOKS_H
#define BMH_RECOMP_HOOKS_H

#include <stdint.h>

// Force-included into every file in RecompiledFuncs/ (see CMakeLists.txt),
// for whatever the [[patches.hook]] text in bmh.<version>.toml needs beyond
// what N64Recomp's generated recomp.h already provides.

#ifdef __cplusplus
extern "C" {
#endif

// src/game/overlay_loader.cpp: the game's loader copied ROM [rom, rom + size)
// to ram.
void bmh_segment_loaded(uint8_t* rdram, uint32_t rom, int32_t ram, uint32_t size);

// src/game/game_init.cpp: the game is about to swap in a finished frame. Runs
// the menus' and mods' per-frame UI callbacks. ctx is a recomp_context*, which
// recomp.h (included after this header) defines.
void bmh_frame_swap(uint8_t* rdram, void* ctx);

#ifdef __cplusplus
}
#endif

#endif // BMH_RECOMP_HOOKS_H
