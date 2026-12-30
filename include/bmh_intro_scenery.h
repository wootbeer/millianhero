#pragma once

#include <cstdint>

namespace bmh {
    // src/game/intro_scenery.cpp: the intro's sets go on past the 4:3 view.
    void widen_intro_scenery(uint8_t* rdram);
}
