// The Cheats tab (the game's unlocks) and the Hacks tab (GameShark codes),
// kept apart so it's clear which are the game's own. What they do in the
// game: src/game/cheats.cpp.
#include "bmh_cheats.h"

#include "recompui/config.h"

namespace {
    const std::string cheats_id = "cheats";
    const std::string hacks_id = "hacks";
}

void bmh::cheats::add_tabs() {
    // The Cheats tab shows them as they are in the list.
    recompui::config::set_option_order(hacks_id, {
        "infinite_health", "infinite_lives", "bomb_power", "fire_power", "extra_gems", "score",
        "moon_jump", "high_jump", "levitate", "slower_gameplay",
        "debug_mode", "debug_display", "sound_display", "test_map",
    });
    recompui::config::create_config_tab("Cheats", cheats_id, false);
    recompui::config::create_config_tab("Hacks", hacks_id, false);
    const std::vector<Cheat>& all = list();
    for (size_t i = 0; i < all.size(); i++) {
        const Cheat& cheat = all[i];
        // Looked up by id each time: the Config& create_config_tab() returns
        // lives in a container that moves when later tabs are made.
        recomp::config::Config& tab = recompui::config::get_config(cheat.tab == Tab::Cheats ? cheats_id : hacks_id);
        if (cheat.choices.empty()) {
            tab.add_bool_option(cheat.id, cheat.name, cheat.description, false);
        }
        else {
            std::vector<recomp::config::ConfigOptionEnumOption> options;
            for (size_t c = 0; c < cheat.choices.size(); c++) {
                options.emplace_back((uint32_t)c, cheat.choices[c], cheat.choices[c]);
            }
            tab.add_enum_option(cheat.id, cheat.name, cheat.description, options, 0u);
        }
        // Also called when the saved settings load.
        tab.add_option_change_callback(cheat.id,
            [i](recomp::config::ConfigValueVariant value, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
                if (const bool* on = std::get_if<bool>(&value)) {
                    set_value(i, *on ? 1 : 0);
                }
                else if (const uint32_t* choice = std::get_if<uint32_t>(&value)) {
                    set_value(i, *choice);
                }
            });
    }
}
