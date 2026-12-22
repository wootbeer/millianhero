// Second Player (General tab): with it on, the next controller that presses a
// button after player 1's joins as player 2, a second Bomberman in the stages
// (src/game/coop.cpp). Player 1 keeps the keyboard, the mouse and every other
// controller; player 2 reads that one controller with the same controller
// bindings (lib-patches/RecompFrontend/0021). Nothing to assign: the frontend
// stays in single player mode, and its Controls tab is the usual one.
#include <atomic>

#include "recompinput/input_state.h"

#include "bmh_config.h"
#include "bmh_second_player.h"

namespace {
    // Player 1's controller: the first one to press a button (-1 until then).
    SDL_JoystickID player1 = -1;
    std::atomic<SDL_JoystickID> player2 = -1;
    std::atomic<int> netplay_present = -1; // -1 not in netplay
}

void bmh::second_player::set_netplay_present(bool present) {
    netplay_present.store(present ? 1 : 0);
}

void bmh::second_player::update() {
    const bool on = bmh::config::get_second_player();
    SDL_JoystickID p2 = player2.load();

    if (p2 >= 0 && (!on || !recompinput::is_controller_connected(p2))) {
        p2 = -1;
    }
    if (player1 >= 0 && !recompinput::is_controller_connected(player1)) {
        player1 = -1;
    }
    // Player 1's controller is the first to press a button, but never player 2's.
    if (player1 < 0) {
        player1 = recompinput::get_controller_pressing_button(p2);
    }
    // Player 2 is another one pressing a button once player 1 has one.
    if (on && p2 < 0 && player1 >= 0 && !recompinput::game_input_disabled()) {
        p2 = recompinput::get_controller_pressing_button(player1);
    }

    if (p2 != player2.load()) {
        player2.store(p2);
        recompinput::set_second_player_controller(p2);
    }
}

bool bmh::second_player::joined() {
    if (const int present = netplay_present.load(); present >= 0) {
        return present == 1;
    }
    return player2.load() >= 0 && bmh::config::get_second_player();
}
