// Second Player (Co-op tab): with it on, a controller that presses a button
// joins as player 2, a second Bomberman in the stages (src/game/coop.cpp).
// Player 1 keeps the keyboard, the mouse and every other controller; player 2
// reads that one controller with the same controller bindings
// (lib-patches/RecompFrontend/0021). Nothing to assign: the frontend stays in
// single player mode, and its Controls tab is the usual one.
//
// Which controller (Player 1 Plays With): player 1 on a controller has the
// first to press a button, and player 2 the next. Player 1 on the keyboard (or
// Android's touch controls) has none, so the first one to press a button in a
// stage is player 2's; it goes on working the game's menus and maps, which only
// read port 1, as player 1's until then and between stages. Automatic takes
// player 1 to be on the keyboard with one controller connected, or once its
// keys have been used in the stage (Windows can list more controllers than
// there are, or one twice).
#include <atomic>
#include <chrono>
#include <cstdio>

#include "recompinput/input_state.h"
#include "recompinput/profiles.h"

#include "bmh_config.h"
#include "bmh_second_player.h"

namespace {
    // Player 1's controller: the first one to press a button (-1 until then).
    SDL_JoystickID player1 = -1;
    std::atomic<SDL_JoystickID> player2 = -1;
    std::atomic<int> netplay_present = -1; // -1 not in netplay
    std::atomic<int64_t> last_stage_update = 0;

    int64_t now_ms() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // A stage is running: not paused, nor on a menu or map, nor loading.
    bool stage_running() {
        const int64_t last = last_stage_update.load();
        return last != 0 && now_ms() - last < 500;
    }

    // Any key of player 1's keyboard controls for the game held.
    bool keyboard_used() {
        using recompinput::GameInput;
        const int profile = recompinput::profiles::get_sp_keyboard_profile_index();
        if (profile < 0) {
            return false;
        }
        for (int input = 0; input < (int)GameInput::COUNT; input++) {
            const bool axis = input >= (int)GameInput::Y_AXIS_POS && input <= (int)GameInput::X_AXIS_POS;
            const bool button = input >= (int)GameInput::A && input <= (int)GameInput::DPAD_RIGHT;
            if (!axis && !button) {
                continue;
            }
            for (size_t i = 0; i < recompinput::num_bindings_per_input; i++) {
                const recompinput::InputField& field = recompinput::profiles::get_input_binding(profile, (GameInput)input, i);
                if (field.input_type == recompinput::InputType::Keyboard && recompinput::get_input_digital(0, field)) {
                    return true;
                }
            }
        }
        return false;
    }

    // The keyboard has been used in this stage, with no controller joined before that.
    bool keyboard_in_stage = false;

    bool player1_on_keyboard() {
        switch (bmh::config::get_player1_controls()) {
        case bmh::config::Player1Controls::Keyboard:
            return true;
        case bmh::config::Player1Controls::Controller:
            return false;
        default:
#if defined(__ANDROID__)
            return false; // a handheld's own controls are often the only ones
#else
            return keyboard_in_stage || recompinput::get_connected_controller_count() == 1;
#endif
        }
    }
}

void bmh::second_player::in_stage() {
    last_stage_update.store(now_ms());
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
    const bool in_stage = stage_running();
    if (p2 < 0) {
        keyboard_in_stage = on && in_stage && (keyboard_in_stage || keyboard_used());
    }
    const bool keyboard = on && player1_on_keyboard();
    if (keyboard) {
        player1 = -1;
        if (p2 < 0 && in_stage && !recompinput::game_input_disabled()) {
            p2 = recompinput::get_controller_pressing_button(-1);
        }
    }
    else {
        // Player 1's controller is the first to press a button, but never player 2's.
        if (player1 < 0) {
            player1 = recompinput::get_controller_pressing_button(p2);
        }
        // Player 2 is another one pressing a button once player 1 has one.
        if (on && p2 < 0 && player1 >= 0 && !recompinput::game_input_disabled()) {
            p2 = recompinput::get_controller_pressing_button(player1);
        }
    }

    if (p2 != player2.load()) {
        player2.store(p2);
        fprintf(stderr, p2 >= 0 ? "[BMH] player 2 joined on controller %d (player 1: %s)\n" : "[BMH] player 2 left\n",
            (int)p2, keyboard ? "keyboard" : "controller");
    }
    // Player 1 on the keyboard: outside a stage player 2's controller is player 1's too.
    const SDL_JoystickID apart = keyboard && !in_stage ? -1 : p2;
    recompinput::set_second_player_controller(apart, keyboard);
}

bool bmh::second_player::joined() {
    if (const int present = netplay_present.load(); present >= 0) {
        return present == 1;
    }
    return player2.load() >= 0 && bmh::config::get_second_player();
}
