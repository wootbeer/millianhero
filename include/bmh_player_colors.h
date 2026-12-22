#ifndef __BMH_PLAYER_COLORS_H__
#define __BMH_PLAYER_COLORS_H__

#include <cstdint>

// Each player's color (src/game/player_colors.cpp).
namespace bmh::player_colors {
    // Where the display list is being written: before a player's draw.
    uint32_t display_list_head(uint8_t* rdram);
    // After player (0 or 1)'s draw, which started writing at start: its
    // Bomberman in its color.
    void recolor(uint8_t* rdram, int player, uint32_t start);
}

#endif
