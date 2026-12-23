#pragma once
#include <cstdint>

// The Japanese version with the USA version's English text
// (src/game/english_text.cpp).
namespace bmh::english_text {
    // Whether the USA ROM, which the text comes from, is installed.
    bool available();
    // After the game's loader copies a file (bmh_segment_loaded).
    void segment_loaded(uint8_t* rdram, uint32_t rom, uint32_t ram, uint32_t size);
}
