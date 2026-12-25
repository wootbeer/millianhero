// Screen Filter, Bloom and Texture Packs on the Graphics tab. The filter and
// bloom are handed to RT64 every frame (apply_frame_options, from update_gfx
// in src/main/main.cpp).
#include "bmh_config.h"
#include "bmh_android.h"
#include "bmh_texture_packs.h"

#include <filesystem>

#ifdef _WIN32
#include "SDL.h"
#else
#include "SDL2/SDL.h"
#endif

#include "recompui/config.h"
#include "ultramodern/config.hpp"
#include "recompui/renderer.h"
#include "rt64_rice_packs.h"
#include "rt64_screen_filter.h"
#include "util/file.h"

namespace {
    bool graphics_options_added = false;

    const std::string screen_filter_id = "screen_filter";
    const std::vector<recomp::config::ConfigOptionEnumOption> screen_filter_options = {
        {0, "None", "None"},
        {1, "CRT", "CRT"},
        {2, "Scanlines", "Scanlines"},
        {3, "LCD", "LCD"},
    };

    const std::string bloom_id = "bloom";
    const std::vector<recomp::config::ConfigOptionEnumOption> bloom_options = {
        {0, "Off", "Off"},
        {1, "Low", "Low"},
        {2, "High", "High"},
    };

    const std::string texture_packs_id = "texture_packs";

    std::filesystem::path texture_packs_path() {
        return recompui::file::get_app_folder_path() / "texture_packs";
    }

    // Opens a folder in the system's file manager.
    void open_folder(const std::filesystem::path& path) {
        std::string url = "file:///";
        for (char c : path.generic_u8string()) {
            if (c == ' ') {
                url += "%20";
            }
            else if (!(url.size() == 8 && c == '/')) { // no fourth slash before a Linux path
                url += c;
            }
        }
        SDL_OpenURL(url.c_str());
    }
}

// At the end of the Graphics tab.
void bmh::config::add_graphics_options(recomp::config::Config& graphics) {
    graphics_options_added = true;
    bmh::config::add_frame_generation_options(graphics);
    graphics.add_enum_option(screen_filter_id, "Screen Filter", "", screen_filter_options, 0);
    graphics.add_enum_option(bloom_id, "Bloom", "", bloom_options, 0);
    graphics.add_bool_option(
        texture_packs_id,
        "Texture Packs",
        "Loads the Rice Video texture packs (an emulator's hires_texture packs) in the texture_packs "
        "folder; <b>Install Pack</b> adds one from a .zip. RT64 packs (.rtz) are installed and turned on "
        "and off in the Mods menu instead."
        "<br/><br/>"
        "Can only be changed before the game starts.",
        true
    );
    graphics.add_option_change_callback(texture_packs_id,
        [](recomp::config::ConfigValueVariant, recomp::config::ConfigValueVariant, recomp::config::OptionChangeContext) {
            bmh::config::apply_texture_packs();
        });
#if !defined(__ANDROID__)
    // On Android the folder is in the app's private storage, which no file manager can open.
    recompui::config::add_option_button(texture_packs_id, "Open Folder", []() {
        std::error_code dir_ec;
        std::filesystem::create_directories(texture_packs_path(), dir_ec);
        open_folder(texture_packs_path());
    });
#endif
    recompui::config::add_more_option_button(texture_packs_id, "Install Pack", []() {
        bmh::texture_packs::ask_and_install(texture_packs_path(), bmh::config::apply_texture_packs);
    });
#if defined(__ANDROID__)
    recompui::config::add_more_option_button(texture_packs_id, "Remove Packs", []() {
        bmh::texture_packs::ask_and_remove_all(texture_packs_path(), bmh::config::apply_texture_packs);
    });
    bmh::android::add_gpu_driver_option(graphics);
#endif
}

void bmh::config::apply_texture_packs() {
    std::error_code ec;
    std::filesystem::create_directories(texture_packs_path(), ec);
    bool enabled = !graphics_options_added
        || std::get<bool>(recompui::config::get_graphics_config().get_option_value(texture_packs_id));
    RT64::setRiceTextureDirectories(enabled ? std::vector<std::filesystem::path>{ texture_packs_path() } : std::vector<std::filesystem::path>{});
    recompui::renderer::trigger_texture_pack_update();
}

void bmh::config::lock_game_start_options() {
    lock_general_start_options();
    if (graphics_options_added) {
        recompui::config::get_graphics_config().update_option_disabled(texture_packs_id, true);
    }
}

uint32_t bmh::config::get_screen_filter() {
    if (!graphics_options_added) {
        return 0;
    }
    return std::get<uint32_t>(recompui::config::get_graphics_config().get_option_value(screen_filter_id));
}

uint32_t bmh::config::get_bloom() {
    if (!graphics_options_added) {
        return 0;
    }
    return std::get<uint32_t>(recompui::config::get_graphics_config().get_option_value(bloom_id));
}

void bmh::config::apply_frame_options() {
    RT64::setScreenFilter(static_cast<RT64::ScreenFilter>(get_screen_filter()));
    RT64::setBloom(static_cast<RT64::Bloom>(get_bloom()));
}
