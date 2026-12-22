#ifndef __BMH_COOP_H__
#define __BMH_COOP_H__

#include <cstdint>

#include "recomp.h"

// Co-op (src/game/coop.cpp).
namespace bmh::coop {
    // Player 2's part of the HUD, drawn at the end of the HUD (src/game/hud.cpp).
    void draw_hud(uint8_t* rdram, recomp_context* ctx);
}

#endif
