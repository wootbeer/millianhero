#ifndef __BMH_COOP_H__
#define __BMH_COOP_H__

#include <cstdint>

#include "recomp.h"

// Co-op (src/game/coop.cpp).
namespace bmh::coop {
    // Player 2's part of the HUD, drawn at the end of the HUD (src/game/hud.cpp).
    void draw_hud(uint8_t* rdram, recomp_context* ctx);
    // Whether draw_hud draws player 2's part now.
    bool hud_shown(uint8_t* rdram);
    // Before each drawing of a scene: whether the last one was shown. If not, what blinks doesn't
    // count it (src/game/overlay_loader.cpp).
    void count_blinks(uint8_t* rdram, bool shown);
    // How far apart the two bomb and fire rows are. Player 1's, the game's own, moves up by this
    // to be the first, as in the health rows (src/game/hud.cpp).
    constexpr int kHudRow = 20;
    // Netplay, the joiner whose host has gone (src/main/main.cpp): at the
    // stage's next update player 2's Bomberman takes player 1's place, and
    // with it the camera, the HUD's first row and port 1. Any thread.
    void take_over_player1();
}

#endif
