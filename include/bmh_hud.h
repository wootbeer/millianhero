#ifndef __BMH_HUD_H__
#define __BMH_HUD_H__

#include <cstdint>

#include "recomp.h"

// The HUD's own drawing (src/game/hud.cpp), for elements added to it. Call
// only while the HUD draws (bmh::coop::draw_hud): they are anchored with it.
// Coordinates are the HUD's (320x240).
namespace bmh::hud {
    // How far the HUD has slid out: added to y at the bottom, taken from it at the top.
    int slide(uint8_t* rdram);
    void draw_sprite(uint8_t* rdram, recomp_context* ctx, int sprite, int x, int y);
    void draw_number(uint8_t* rdram, recomp_context* ctx, int number, int x, int y, int digits);
}

#endif
