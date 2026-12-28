// Game-specific options on the General tab, and on Android the Touch Controls
// tab. See include/bmh_config.h.
#include "bmh_config.h"
#include "bmh_android.h"

#include "recompui/config.h"

namespace {
    const std::string rumble_pak_id = "rumble_pak";
    const std::string english_text_id = "english_text";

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
        english_text_id,
        "English Text (Japanese Version)",
        "Plays the Japanese version with the USA version's English text, taken from your USA ROM: both ROMs must be installed."
        "<br/><br/>"
        "Takes effect when the game starts. Online, the host's setting is used, and both players need both ROMs when it's on.",
        false
    );

    // Shown on the Controls tab, above the mappings, instead
    // (lib-patches/RecompFrontend/0002).
    recompui::config::show_option_on_controls_tab(recompui::config::general::id, recompui::config::general::options::joystick_deadzone);

    recompui::config::set_option_order(recompui::config::general::id, {
        rumble_pak_id, recompui::config::general::options::rumble_strength,
        recompui::config::general::options::background_input_mode, english_text_id,
    });
}

bool bmh::config::get_rumble_pak() {
    if (!options_added) {
        return false;
    }
    return std::get<bool>(recompui::config::get_general_config().get_option_value(rumble_pak_id));
}

bool bmh::config::get_english_text() {
    if (const SharedSettings* s = shared_settings_in_use()) {
        return s->english_text != 0;
    }
    if (!options_added) {
        return false;
    }
    return std::get<bool>(recompui::config::get_general_config().get_option_value(english_text_id));
}

void bmh::config::lock_general_start_options() {
    if (options_added) {
        recompui::config::get_general_config().update_option_disabled(english_text_id, true);
    }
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

    touch.add_bool_option(
        "touch_chat_button",
        "Chat Button",
        "The CHAT button in netplay, at the top of the screen. A controller's Chat button (Controls tab) opens the chat "
        "either way.",
        true
    );
    touch.add_option_change_callback("touch_chat_button", [](recomp::config::ConfigValueVariant value, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
        bmh::android::set_chat_button(std::get<bool>(value));
    });
}
#endif
