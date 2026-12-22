#pragma once
// The Cheats tab (unlocks) and the Hacks tab (GameShark codes), in
// src/main/cheats_config.cpp, and what each does in the game
// (src/game/cheats.cpp).
#include <cstdint>
#include <string>
#include <vector>

namespace bmh::cheats {
    enum class Tab { Cheats, Hacks };

    struct Cheat {
        std::string id;          // saved in cheats.json / hacks.json
        std::string name;
        std::string description;
        Tab tab;
        // Empty: an on/off toggle. Otherwise a picker's choices, the first
        // being "Off".
        std::vector<std::string> choices;
    };

    // Every cheat, in menu order.
    const std::vector<Cheat>& list();

    // The value of cheat `index` in list(): 0/1 for a toggle, the choice
    // otherwise. The game picks it up on its next frame.
    void set_value(size_t index, uint32_t value);

    // This PC's values, in list() order, into out (up to max); how many.
    size_t get_values(uint32_t* out, size_t max);
    // Netplay: the session's values (the host's) from now on, whatever the
    // tabs say; a value past a cheat's choices is taken as its last.
    void use_values(const uint32_t* values, size_t count);

    // Adds the Cheats and Hacks tabs. Call before recompui::config::finalize().
    void add_tabs();

    // Once a frame, on the game thread (src/game/game_init.cpp).
    void on_frame(uint8_t* rdram);
}
