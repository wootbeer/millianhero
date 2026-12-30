// The Co-op tab: the second player, how co-op plays, and each player's
// color. See include/bmh_config.h; what they do: src/game/coop.cpp and
// src/game/player_colors.cpp.
#include "bmh_config.h"

#include <atomic>
#include <vector>

#include "bmh_cheats.h"
#include "bmh_english_text.h"
#include "recompui/config.h"

namespace {
    const std::string coop_tab_id = "coop";
    const std::string second_player_id = "second_player";
    const std::string player1_controls_id = "player1_controls";
    const std::string coop_health_id = "coop_health";
    const std::string coop_friendly_fire_id = "coop_friendly_fire";
    const std::string coop_in_view_id = "coop_keep_in_view";
    const std::string color_id[2] = { "player1_color", "player2_color" };
    const std::string hue_id[2] = { "player1_hue", "player2_hue" };

    // Looked up by id on each read: the Config& create_config_tab() returns
    // lives in a container that moves when later tabs are created.
    bool options_added = false;

    // Netplay: the session's settings (the host's, with each player's
    // color), in place of this PC's own from use_shared_settings() on.
    // Set before the game starts and, once a session plays, only by the
    // host for a player joining (BMH_NETPLAY), so read without a lock.
    bmh::config::SharedSettings shared{};
    std::atomic<bool> shared_set{ false };

    const bmh::config::SharedSettings* in_use() {
        return shared_set.load() ? &shared : nullptr;
    }
}

void bmh::config::add_coop_tab() {
    recompui::config::create_config_tab("Co-op", coop_tab_id, false);
    recomp::config::Config& coop = recompui::config::get_config(coop_tab_id);
    options_added = true;

    coop.add_bool_option(
        second_player_id,
        "Second Player",
#if defined(__ANDROID__)
        "A second Bomberman for a second controller: in a stage, player 2 presses a button on "
        "theirs to join beside player 1. Player 1 keeps the camera. With one controller and the "
        "touch controls, set Player 1 Plays With to Touch."
#else
        "A second Bomberman: in a stage, player 2 presses a button on their controller to join "
        "beside player 1. With one controller connected, player 1 plays with the keyboard; with "
        "two, each player has one. Player 1 keeps the camera."
#endif
        "<br/><br/>"
        "Player 2 leaves when this is turned off or their controller is disconnected.",
        false
    );
    coop.add_enum_option(
        player1_controls_id,
        "Player 1 Plays With",
#if defined(__ANDROID__)
        "With a second player: what player 1 plays with."
        "<br/><br/>"
        "<b>Automatic</b> and <b>Controller</b>: the first controller to press a button is player "
        "1's, the next one player 2's."
        "<br/>"
        "<b>Touch</b>: the touch controls; any controller joins as player 2.",
#else
        "With a second player: what player 1 plays with."
        "<br/><br/>"
        "<b>Automatic</b>: the keyboard if one controller is connected or its keys have been "
        "used in the stage, else a controller."
        "<br/>"
        "<b>Keyboard</b>: the first controller to press a button in a stage is player 2's, however "
        "many are connected."
        "<br/>"
        "<b>Controller</b>: the first controller to press a button is player 1's, the next one "
        "player 2's."
        "<br/><br/>"
        "Player 1 on the keyboard: player 2's controller still works the game's own menus and maps.",
#endif
        std::vector<recomp::config::ConfigOptionEnumOption>{
            {(uint32_t)bmh::config::Player1Controls::Automatic, "Automatic", "Automatic"},
#if defined(__ANDROID__)
            {(uint32_t)bmh::config::Player1Controls::Keyboard, "Keyboard", "Touch"},
#else
            {(uint32_t)bmh::config::Player1Controls::Keyboard, "Keyboard", "Keyboard"},
#endif
            {(uint32_t)bmh::config::Player1Controls::Controller, "Controller", "Controller"},
        },
        (uint32_t)bmh::config::Player1Controls::Automatic
    );
    coop.add_option_disable_dependency(player1_controls_id, second_player_id, false);
    coop.add_enum_option(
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
    coop.add_bool_option(
        coop_friendly_fire_id,
        "Co-op Friendly Fire",
        "With a second player: whether one player's bomb blasts hurt the other. A player's own "
        "blasts hurt them either way, as with one player.",
        false
    );
    coop.add_enum_option(
        coop_in_view_id,
        "Keep Player 2 in View",
        "With a second player: whether player 2 can end up outside the picture."
        "<br/><br/>"
        "<b>Off</b>: player 2 can walk out of it, and player 1 can leave them behind."
        "<br/>"
        "<b>Player 2 Stops</b>: player 2 waits at the picture's edge until player 1 moves the camera. "
        "Player 1 can still leave them behind; they can then walk back freely."
        "<br/>"
        "<b>Both Stop</b>: player 1 also stops where going on would leave player 2 behind, until "
        "player 2 catches up."
        "<br/><br/>"
        "On foot only, not in the vehicle stages. In netplay the edges are those of a 4:3 picture, "
        "which every player's window shows.",
        std::vector<recomp::config::ConfigOptionEnumOption>{
            {(uint32_t)bmh::config::KeepInView::Off, "Off", "Off"},
            {(uint32_t)bmh::config::KeepInView::Player2, "Player2", "Player 2 Stops"},
            {(uint32_t)bmh::config::KeepInView::Both, "Both", "Both Stop"},
        },
        (uint32_t)bmh::config::KeepInView::Off
    );

    std::vector<recomp::config::ConfigOptionEnumOption> colors;
    const std::vector<std::string>& names = player_color_names();
    for (size_t i = 0; i < names.size(); i++) {
        colors.emplace_back((uint32_t)i, names[i], names[i]);
    }
    for (int player = 0; player < 2; player++) {
        const std::string n = std::to_string(player + 1);
        coop.add_enum_option(
            color_id[player],
            "Player " + n + " Color",
            "Player " + n + "'s Bomberman: the suit in this color, and the gloves, boots and "
            "antenna in a matching one. <b>Custom</b> uses Player " + n + " Custom Hue.",
            colors,
            (uint32_t)player // White, Black
        );
        coop.add_number_option(
            hue_id[player],
            "Player " + n + " Custom Hue",
            "The color around the color wheel, in degrees (0 red, 120 green, 240 blue), for "
            "Player " + n + " Color's Custom.",
            0, 359, 1, 0, false, player == 0 ? 200 : 30
        );
        // The hue only shows while the color is Custom (the last).
        std::vector<recomp::config::ConfigValueVariant> presets;
        for (uint32_t i = 0; i + 1 < names.size(); i++) {
            presets.emplace_back(i);
        }
        coop.add_option_hidden_dependency(hue_id[player], color_id[player], presets);
    }
}

bool bmh::config::get_second_player() {
    if (!options_added) {
        return false;
    }
    return std::get<bool>(recompui::config::get_config(coop_tab_id).get_option_value(second_player_id));
}

bmh::config::Player1Controls bmh::config::get_player1_controls() {
    if (!options_added) {
        return Player1Controls::Automatic;
    }
    return (Player1Controls)std::get<uint32_t>(recompui::config::get_config(coop_tab_id).get_option_value(player1_controls_id));
}

bool bmh::config::get_coop_shared_health() {
    if (const SharedSettings* s = in_use()) {
        return s->coop_health == 0;
    }
    if (!options_added) {
        return false;
    }
    return std::get<uint32_t>(recompui::config::get_config(coop_tab_id).get_option_value(coop_health_id)) == 0;
}

bool bmh::config::get_coop_friendly_fire() {
    if (const SharedSettings* s = in_use()) {
        return s->friendly_fire != 0;
    }
    if (!options_added) {
        return false;
    }
    return std::get<bool>(recompui::config::get_config(coop_tab_id).get_option_value(coop_friendly_fire_id));
}

bmh::config::KeepInView bmh::config::get_coop_keep_in_view() {
    if (const SharedSettings* s = in_use()) {
        return (KeepInView)s->keep_in_view;
    }
    if (!options_added) {
        return KeepInView::Off;
    }
    return (KeepInView)std::get<uint32_t>(recompui::config::get_config(coop_tab_id).get_option_value(coop_in_view_id));
}

uint32_t bmh::config::get_player_color(int player) {
    if (const SharedSettings* s = in_use()) {
        return s->color[player & 3];
    }
    if (!options_added) {
        return (uint32_t)player;
    }
    return std::get<uint32_t>(recompui::config::get_config(coop_tab_id).get_option_value(color_id[player & 1]));
}

int bmh::config::get_player_hue(int player) {
    if (const SharedSettings* s = in_use()) {
        return (int)(s->hue[player & 3] % 360);
    }
    if (!options_added) {
        return 0;
    }
    return (int)std::get<double>(recompui::config::get_config(coop_tab_id).get_option_value(hue_id[player & 1]));
}

bmh::config::SharedSettings bmh::config::get_shared_settings() {
    SharedSettings settings;
    settings.coop_health = get_coop_shared_health() ? 0u : 1u;
    settings.friendly_fire = get_coop_friendly_fire() ? 1u : 0u;
    settings.keep_in_view = (uint32_t)get_coop_keep_in_view();
    settings.object_distance = get_object_distance();
    settings.terrain_distance = get_terrain_distance();
    settings.english_text = get_english_text() && bmh::english_text::available() ? 1u : 0u;
    bmh::cheats::get_values(settings.cheats, kSharedCheats);
    for (int player = 0; player < 2; player++) {
        settings.color[player] = get_player_color(player);
        settings.hue[player] = (uint32_t)get_player_hue(player);
    }
    return settings;
}

void bmh::config::use_shared_settings(const SharedSettings& settings) {
    shared = settings;
    shared_set.store(true);
    bmh::cheats::use_values(settings.cheats, kSharedCheats);
}

const bmh::config::SharedSettings* bmh::config::shared_settings_in_use() {
    return in_use();
}

std::string bmh::config::describe_shared_settings(const SharedSettings& settings) {
    std::string text;
    text += std::string("Co-op Health: ") + (settings.coop_health == 0 ? "Shared" : "Separate") + "\n";
    text += std::string("Friendly Fire: ") + (settings.friendly_fire != 0 ? "On" : "Off") + "\n";
    text += std::string("Keep Player 2 in View: ") + (settings.keep_in_view == 0 ? "Off" : settings.keep_in_view == 1 ? "Player 2 Stops" : "Both Stop") + "\n";
    if (settings.terrain_distance != 0) {
        text += std::string("Terrain Draw Distance: ") + (settings.terrain_distance == 1 ? "Far" : "Farthest") + "\n";
    }
    if (settings.object_distance != 0) {
        text += std::string("Object Draw Distance: ") + (settings.object_distance == 1 ? "Far" : "Farthest") + "\n";
    }
    if (settings.english_text != 0) {
        text += "English Text (Japanese Version): On\n";
    }
    const std::vector<bmh::cheats::Cheat>& cheats = bmh::cheats::list();
    std::string on;
    for (size_t i = 0; i < cheats.size() && i < (size_t)kSharedCheats; i++) {
        const uint32_t value = settings.cheats[i];
        if (value == 0) {
            continue;
        }
        std::string name = cheats[i].name;
        if (!cheats[i].choices.empty() && value < cheats[i].choices.size()) {
            name += " (" + cheats[i].choices[value] + ")";
        }
        on += (on.empty() ? "" : ", ") + name;
    }
    text += "Cheats and hacks: " + (on.empty() ? std::string("none") : on);
    return text;
}
