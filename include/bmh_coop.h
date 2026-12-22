#ifndef __BMH_COOP_H__
#define __BMH_COOP_H__

#include <cstdint>

#include "recomp.h"

// Co-op (src/game/coop.cpp).
namespace bmh::coop {
    // Player 2's part of the HUD, drawn at the end of the HUD (src/game/hud.cpp).
    void draw_hud(uint8_t* rdram, recomp_context* ctx);
    // Netplay, the joiner whose host has gone (src/main/main.cpp): at the
    // stage's next update player 2's Bomberman takes player 1's place, and
    // with it the camera, the HUD's first row and port 1. Any thread.
    void take_over_player1();
}

#endif
