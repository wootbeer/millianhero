#ifndef __BMH_CONFIG_H__
#define __BMH_CONFIG_H__

#include <filesystem>
#include <string>
#include <vector>

#include "librecomp/config.hpp"
#include "recomp.h"

// The game's own options: General tab (src/main/game_config.cpp) and the
// Graphics tab's additions (src/main/graphics_config.cpp).
namespace bmh::config {
    // Adds this game's options to the General tab. Call between
    // recompui::config::create_general_tab() and recompui::config::finalize().
    void add_general_options(recomp::config::Config& general);

    bool get_rumble_pak();
    // English Text (General tab): the Japanese version with the USA
    // version's text (src/game/english_text.cpp).
    bool get_english_text();
    // The Co-op tab (src/main/coop_config.cpp): call before
    // recompui::config::finalize().
    void add_coop_tab();

    // The Sound tab's Music Volume and Sound Effects Volume
    // (src/main/sound_volumes.cpp), and applying a change of Music Volume
    // to the music playing (each frame, from the game's thread).
    void add_sound_volume_options(recomp::config::Config& sound);
    void update_sound_volumes(uint8_t* rdram, recomp_context* ctx);
    // Headphones, Echo, Deep Bass and Night Mode (src/main/sound_effects.cpp),
    // and applying them to stereo samples from -1 to 1.
    void add_sound_effect_options(recomp::config::Config& sound);
    void apply_sound_effects(float* samples, size_t frames, uint32_t rate);
    // Second Player (src/main/second_player.cpp), and what player 1 plays with then.
    bool get_second_player();
    enum class Player1Controls : uint32_t { Automatic, Keyboard, Controller };
    Player1Controls get_player1_controls();
    // Co-op Health (General tab): Shared (true) or Separate.
    bool get_coop_shared_health();
    // Co-op Friendly Fire (General tab): one player's blasts hurt the other.
    bool get_coop_friendly_fire();
    // Keep Player 2 in View (Co-op tab): player 2 stops at the picture's edge, or both players do.
    enum class KeepInView : uint32_t { Off, Player2, Both };
    KeepInView get_coop_keep_in_view();
    // Player 1 or 2's Color: an index into player_color_names()
    // (src/game/player_colors.cpp), and the hue for Custom.
    uint32_t get_player_color(int player);
    int get_player_hue(int player);
    const std::vector<std::string>& player_color_names();

    // Netplay (src/main/netplay.cpp): the settings that change what the game
    // does, which every PC in a session must have the same, the host's; and
    // each port's player's color, their own.
    constexpr int kSharedCheats = 48;
    struct SharedSettings {
        uint32_t coop_health = 1;   // Co-op Health: 0 Shared, 1 Separate
        uint32_t friendly_fire = 0;
        uint32_t keep_in_view = 0; // KeepInView
        uint32_t cheats[kSharedCheats] = {}; // each Cheats and Hacks option's value (bmh::cheats::list())
        uint32_t color[4] = {};     // each port's player's Color
        uint32_t hue[4] = {};       // and Custom Hue
        uint32_t object_distance = 0; // get_object_distance()
        uint32_t terrain_distance = 0; // get_terrain_distance()
        uint32_t english_text = 0;  // English Text, if the host has the USA ROM for it
    };
    // This PC's (its Player 1 and 2 Colors in color[0] and [1]).
    SharedSettings get_shared_settings();
    // From now on the getters above (and the cheats) give these instead of
    // this PC's own, which stay as they are.
    void use_shared_settings(const SharedSettings& settings);
    // The ones in use, or null if this PC's own are.
    const SharedSettings* shared_settings_in_use();
    // A line per setting, for the player joining.
    std::string describe_shared_settings(const SharedSettings& settings);

#if defined(__ANDROID__)
    // Fills the Touch tab (Android): the on-screen buttons
    // (src/android/touch_controls.cpp). Call on the tab's Config before
    // recompui::config::finalize().
    void add_touch_options(recomp::config::Config& touch);
#endif

    // Free Camera (Controls tab; src/game/free_camera.cpp), its speeds (50 the usual; the mouse's 0 is
    // off) and which ways are swapped.
    bool get_free_camera();
    float get_free_camera_stick_speed();
    float get_free_camera_mouse_speed();
    bool get_free_camera_invert_x();
    bool get_free_camera_invert_y();

    // Show FPS (src/main/fps_counter.cpp); update it as the game's window is.
    bool get_show_fps();
    void update_fps_counter();

    // Object Draw Distance: 0 the game's own, 1 twice as far, 2 to where the
    // level's fog ends (src/game/object_distance.cpp).
    uint32_t get_object_distance();

    // Terrain Draw Distance (Graphics tab): 0 original, 1 far, 2 farthest (src/game/terrain.cpp). In
    // netplay the host's.
    uint32_t get_terrain_distance();
    // Field of View in degrees from top to bottom (50 is the game's) and Glow (0 off, 1 low, 2 high).
    float get_field_of_view();
    uint32_t get_glow();

    // Screen Filter, Bloom and Texture Packs at the end of the Graphics tab
    // (src/main/graphics_config.cpp).
    void add_graphics_options(recomp::config::Config& graphics);
    // Frame Generation: RT64's interpolation or Lossless Scaling's
    // (src/main/frame_generation_config.cpp); from add_graphics_options().
    void add_frame_generation_options(recomp::config::Config& graphics);
    // Once, for settings saved before Original became the game's own 30 (src/main/frame_generation_config.cpp).
    void update_frame_rate_once(const std::filesystem::path& config_dir);
    uint32_t get_screen_filter();
    bool get_screen_filter_overlay_only(); // on menus and the HUD, not the 3D scene
    bool get_show_frame_times();
    uint32_t get_bloom();
    // Hands these tabs' picture options to RT64; once a frame.
    void apply_frame_options();
    // Texture Packs (Graphics tab): loads the texture_packs folder's Rice
    // packs, or none. Call once at startup; the option calls it on changes.
    void apply_texture_packs();
    // Greys out options that only apply before the game starts.
    void lock_game_start_options();
    void lock_general_start_options(); // the General tab's (called by the above)
}

#endif
