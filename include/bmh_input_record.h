#ifndef __BMH_INPUT_RECORD_H__
#define __BMH_INPUT_RECORD_H__

#include <cstdint>

// Input record and replay (src/main/input_record.cpp): BMH_INPUTREC and
// BMH_INPUTPLAY.
namespace bmh::inputrec {
    // What else a controller read decided for the game, from the host's
    // state (the mouse, mostly), that a replay has to apply the same way.
    struct Extras {
        uint32_t flags = 0;
        float yaw = 0.0f, pitch = 0.0f; // kFreeCamera: the turn to the left (-1 to 1) and up (0 to 1), of the most it goes
    };
    // One controller port's read, as it goes to the game (and over the
    // network in netplay).
    struct PortRead {
        int32_t response = 0; // the controller answered
        uint32_t buttons = 0;
        float x = 0.0f, y = 0.0f;
        Extras extras{};
    };
    constexpr uint32_t kFreeCamera = 1u << 0; // player 1 turns the camera (src/game/free_camera.cpp)

    // A recording is being played in place of the live input.
    bool replaying();
    // The next recorded controller read, for `port`; returns whether the
    // controller answered.
    bool replay(int port, uint16_t* buttons, float* x, float* y, Extras* extras);
    // One controller read as the game got it.
    void record(int port, bool response, uint16_t buttons, float x, float y, const Extras& extras);
}

#endif
