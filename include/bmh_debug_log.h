#pragma once
#include <cstdint>
// BMH_DEBUG_LOG=1 in the environment prints what the game does at startup and
// now and then while it runs (segment loads, frames) to stdout.
namespace bmh {
    bool debug_log_enabled();
    // Frames the game has finished since it started.
    uint64_t frame_count();
    // BMH_DEBUG_INPUT="ms:buttons:ms[:x:y];..." presses N64 buttons (a
    // hex mask: A 8000, B 4000, Z 2000, Start 1000, D-pad up/down/left/right
    // 0800/0400/0200/0100, L 0020, R 0010), and holds the stick at x, y
    // (percent, up positive) if given, for a number of milliseconds from a time
    // on (from the game's first controller read), over the controller's own,
    // to test without one. Returns the buttons to
    // add now, and sets *x and *y while the stick is held.
    // A step written "rom@ms:..." counts its time from when the game last
    // loaded the ROM segment at rom (hex; BMH_DEBUG_LOG lists them), so it
    // waits for a screen however long getting there takes.
    // BMH_DEBUG_INPUT2 is the same for the second player (co-op).
    uint16_t debug_input(int port, float* x, float* y);
    void debug_input_segment_loaded(uint32_t rom);
}
