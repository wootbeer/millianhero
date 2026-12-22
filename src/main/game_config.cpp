// Game-specific options on the General tab, and on Android the Touch Controls
// tab. See include/bmh_config.h.
#include "bmh_config.h"
#include "bmh_android.h"

#include "recompui/config.h"

namespace {
    const std::string rumble_pak_id = "rumble_pak";
    const std::string second_player_id = "second_player";
    const std::string coop_health_id = "coop_health";
    const std::string coop_friendly_fire_id = "coop_friendly_fire";

    // Looked up by id on each read: the Config& create_general_tab() returns
    // lives in a container that moves when later tabs are created, so a
    // pointer kept from it dangles.
    bool options_added = false;
}

void bmh::config::add_general_options(recomp::config::Config& general) {
    options_added = true;

    general.add_bool_option(
        rumble_pak_id,
        "Rumble Pak",
        "Plugs a Rumble Pak into the controller, so the game can vibrate it."
        "<br/><br/>"
        "Changing this is like swapping paks: the game notices the next time it checks.",
        true
    );

    general.add_bool_option(
        second_player_id,
        "Second Player",
        "A second Bomberman for a second controller: the next controller that presses a button "
        "after player 1's joins as player 2, with the same controller bindings, and appears "
        "beside player 1 in the stage. Player 1 keeps the keyboard, the mouse and every other "
        "controller, and the camera."
        "<br/><br/>"
        "Player 2 leaves when this is turned off or their controller is disconnected.",
        false
    );
    general.add_enum_option(
        coop_health_id,
        "Co-op Health",
        "How the two Bombermen's health works with a second player."
        "<br/><br/>"
        "<b>Shared</b>: one health bar for both. Either player getting hit takes from it, and when "
        "it runs out the stage starts again and a life is lost, as with one player."
        "<br/>"
        "<b>Separate</b>: each player has their own, shown in two rows. When player 2's runs "
        "out, they come back beside player 1 a moment later for a life; with no lives left they "
        "wait for the next stage. Player 1 running out starts the stage again as usual.",
        std::vector<recomp::config::ConfigOptionEnumOption>{
            {0, "Shared", "Shared"},
            {1, "Separate", "Separate"},
        },
        1
    );
    general.add_bool_option(
        coop_friendly_fire_id,
        "Co-op Friendly Fire",
        "With a second player: whether one player's bomb blasts hurt the other. A player's own "
        "blasts hurt them either way, as with one player.",
        false
    );

    // Shown on the Controls tab, above the mappings, instead
    // (lib-patches/RecompFrontend/0002).
    recompui::config::show_option_on_controls_tab(recompui::config::general::id, recompui::config::general::options::joystick_deadzone);
}

bool bmh::config::get_rumble_pak() {
    if (!options_added) {
        return false;
    }
    return std::get<bool>(recompui::config::get_general_config().get_option_value(rumble_pak_id));
}

bool bmh::config::get_second_player() {
    if (!options_added) {
        return false;
    }
    return std::get<bool>(recompui::config::get_general_config().get_option_value(second_player_id));
}

bool bmh::config::get_coop_shared_health() {
    if (!options_added) {
        return false;
    }
    return std::get<uint32_t>(recompui::config::get_general_config().get_option_value(coop_health_id)) == 0;
}

bool bmh::config::get_coop_friendly_fire() {
    if (!options_added) {
        return false;
    }
    return std::get<bool>(recompui::config::get_general_config().get_option_value(coop_friendly_fire_id));
}

#if defined(__ANDROID__)
// The on-screen buttons (src/android/touch_controls.cpp), which read these through the change
// callbacks (also run when the saved settings load).
void bmh::config::add_touch_options(recomp::config::Config& touch) {
    touch.add_enum_option(
        "touch_buttons",
        "On-screen Buttons",
        "The buttons for playing without a controller: a stick to move, the game's buttons, START "
        "and MENU."
        "<br/><br/>"
        "<b>Auto</b>: shown unless a controller is connected (a handheld's own controls count)."
        "<br/>"
        "<b>Always</b>, <b>Never</b>: whether or not one is.",
        std::vector<recomp::config::ConfigOptionEnumOption>{
            {(uint32_t)bmh::android::TouchButtons::Auto, "Auto", "Auto"},
            {(uint32_t)bmh::android::TouchButtons::Always, "Always", "Always"},
            {(uint32_t)bmh::android::TouchButtons::Never, "Never", "Never"},
        },
        bmh::android::TouchButtons::Auto
    );
    touch.add_option_change_callback("touch_buttons", [](recomp::config::ConfigValueVariant value, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
        bmh::android::set_touch_buttons((bmh::android::TouchButtons)std::get<uint32_t>(value));
    });

    touch.add_number_option(
        "touch_size",
        "Button Size",
        "The size of the on-screen buttons.",
        90, 180, 5, 0, true, 100
    );
    touch.add_option_change_callback("touch_size", [](recomp::config::ConfigValueVariant value, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
        bmh::android::set_touch_size(std::get<double>(value));
    });

    touch.add_number_option(
        "touch_opacity",
        "Button Opacity",
        "How solid the on-screen buttons are drawn.",
        30, 100, 5, 0, true, 30
    );
    touch.add_option_change_callback("touch_opacity", [](recomp::config::ConfigValueVariant value, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
        bmh::android::set_touch_opacity(std::get<double>(value));
    });
}
#endif
