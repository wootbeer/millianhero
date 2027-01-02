#pragma once
// Free Camera (src/game/free_camera.cpp): the right stick and the mouse turn the camera in the
// on-foot stages.
#include <cstdint>

#include "bmh_input_record.h"

namespace bmh::free_camera {
    // Before the game starts: the mouse.
    // BMH_MOUSE_LOG=<file>: notes there each second, and as it changes, what the mouse needs to turn the camera and
    // what came from it. From the window's thread, after its events.
    void log_mouse();
    void init();
    // This PC's player 1 reads their controls: the right stick is the camera's from before() to after(), so
    // it doesn't also press what it's bound to. after() gets the buttons, and adds the mouse's.
    void before_read();
    void after_read(uint16_t* buttons);
    // Netplay: the camera's turn as it goes to every player with this PC's read, and the one that
    // has come back for player 1's port. It stays as it is without `turning` (while typing).
    void send(inputrec::Extras& extras, bool turning);
    void receive(const inputrec::Extras& extras);
}
