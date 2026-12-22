#ifndef BMH_PATCHES_UI_FUNCS_H
#define BMH_PATCHES_UI_FUNCS_H

// recompui includes this file from the game's patches/ folder
// (lib/RecompFrontend/recompui/src/api/ui_api_events.cpp, "Forced game
// includes") for the event structs it hands to mods' UI callbacks. This game
// has no MIPS patches of its own, so it uses recompui's reference copy as is.
#include "../lib/RecompFrontend/recompui/include/recompui/event_structs.h"

#endif // BMH_PATCHES_UI_FUNCS_H
