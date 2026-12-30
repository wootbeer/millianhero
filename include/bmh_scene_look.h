#pragma once

#include <cstdint>

namespace bmh {
    // The Glow option's lights, once for each frame the game has built (src/game/scene_look.cpp).
    void update_glow(uint8_t* rdram);
}
