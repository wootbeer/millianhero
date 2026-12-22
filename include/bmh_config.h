#ifndef __BMH_CONFIG_H__
#define __BMH_CONFIG_H__

#include "librecomp/config.hpp"

// The game's own options: General tab (src/main/game_config.cpp) and the
// Graphics tab's additions (src/main/graphics_config.cpp).
namespace bmh::config {
    // Adds this game's options to the General tab. Call between
    // recompui::config::create_general_tab() and recompui::config::finalize().
    void add_general_options(recomp::config::Config& general);

    bool get_rumble_pak();
    // The Co-op tab (src/main/coop_config.cpp): call before
    // recompui::config::finalize().
    void add_coop_tab();
    // Second Player (src/main/second_player.cpp).
    bool get_second_player();
    // Co-op Health (General tab): Shared (true) or Separate.
    bool get_coop_shared_health();
    // Co-op Friendly Fire (General tab): one player's blasts hurt the other.
    bool get_coop_friendly_fire();
    // Player 1 or 2's Color: an index into player_color_names()
    // (src/game/player_colors.cpp), and the hue for Custom.
    uint32_t get_player_color(int player);
    int get_player_hue(int player);
    const std::vector<std::string>& player_color_names();

#if defined(__ANDROID__)
    // Fills the Touch tab (Android): the on-screen buttons
    // (src/android/touch_controls.cpp). Call on the tab's Config before
    // recompui::config::finalize().
    void add_touch_options(recomp::config::Config& touch);
#endif

    // Screen Filter, Bloom and Texture Packs at the end of the Graphics tab
    // (src/main/graphics_config.cpp).
    void add_graphics_options(recomp::config::Config& graphics);
    // Frame Generation: RT64's interpolation or Lossless Scaling's
    // (src/main/frame_generation_config.cpp); from add_graphics_options().
    void add_frame_generation_options(recomp::config::Config& graphics);
    uint32_t get_screen_filter();
    uint32_t get_bloom();
    // Hands Screen Filter and Bloom to RT64; once a frame.
    void apply_frame_options();
    // Texture Packs (Graphics tab): loads the texture_packs folder's Rice
    // packs, or none. Call once at startup; the option calls it on changes.
    void apply_texture_packs();
    // Greys out options that only apply before the game starts.
    void lock_game_start_options();
}

#endif
