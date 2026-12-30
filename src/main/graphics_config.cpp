// Texture Filtering, 2D Art, Picture Scaling, FXAA, Sharpen, Screen Filter,
// Bloom, Vignette, the picture's colors and Texture Packs on the Graphics tab.
// All but the packs are handed to RT64 every frame (apply_frame_options, from update_gfx
// in src/main/main.cpp).
#include "bmh_config.h"
#include "bmh_android.h"
#include "bmh_texture_packs.h"

#include <algorithm>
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

    const std::string texture_filtering_id = "texture_filtering";
    const std::vector<recomp::config::ConfigOptionEnumOption> texture_filtering_options = {
        {0, "N64", "N64"},
        {1, "Smooth", "Smooth"},
    };

    const std::string art_2d_id = "art_2d"; // RT64::UserConfiguration::Upscale2D
    const std::vector<recomp::config::ConfigOptionEnumOption> art_2d_options = {
        {0, "Pixels", "Pixels"},
        {1, "Mixed", "Mixed"},
        {2, "Smooth", "Smooth"},
    };

    const std::string smooth_menus_id = "smooth_menus";
    const std::string smooth_hud_id = "smooth_hud";

    const std::string show_fps_id = "show_fps";

    const std::string object_distance_id = "object_distance";
    const std::string terrain_distance_id = "terrain_distance";
    const std::vector<recomp::config::ConfigOptionEnumOption> object_distance_options = {
        {0, "Original", "Original"},
        {1, "Far", "Far"},
        {2, "Farthest", "Farthest"},
    };

    const std::string picture_scaling_id = "picture_scaling"; // RT64::UserConfiguration::Filtering
    const std::vector<recomp::config::ConfigOptionEnumOption> picture_scaling_options = {
        {0, "Sharp", "Sharp"},
        {1, "Smooth", "Smooth"},
        {2, "Mixed", "Mixed"},
    };

    const std::string fxaa_id = "fxaa";
    const std::string sharpen_id = "sharpen";
    const std::string vignette_id = "vignette";
    const std::string brightness_id = "brightness";
    const std::string contrast_id = "contrast";
    const std::string gamma_id = "gamma";
    const std::string saturation_id = "saturation";

    uint32_t enum_value(const std::string& id) {
        return std::get<uint32_t>(recompui::config::get_graphics_config().get_option_value(id));
    }

    float percent_value(const std::string& id) {
        return (float)(std::get<double>(recompui::config::get_graphics_config().get_option_value(id)) / 100.0);
    }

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
    graphics.add_enum_option(texture_filtering_id, "Texture Filtering",
        "How textures look up close. <recomp-color primary>N64</recomp-color> blends them as the console does, "
        "<recomp-color primary>Smooth</recomp-color> more evenly.",
        texture_filtering_options, 0);
    graphics.add_enum_option(art_2d_id, "2D Art",
        "How menu and HUD images look above the original resolution. <recomp-color primary>Pixels</recomp-color> keeps "
        "their pixels, <recomp-color primary>Smooth</recomp-color> blends them, and <recomp-color primary>Mixed</recomp-color> "
        "blends only the ones the game stretches.",
        art_2d_options, 1);
    graphics.add_bool_option(smooth_menus_id, "Smooth Menus",
        "Bilinear filtering for the title screen, menus, maps and text, whatever 2D Art is set to.");
    graphics.add_bool_option(smooth_hud_id, "Smooth HUD",
        "Bilinear filtering for the health, score, gems and bombs on screen while playing, whatever 2D Art is set to.");
    graphics.add_bool_option(show_fps_id, "Show FPS",
        "Shows in the top left corner how many frames a second reach the screen, interpolated ones included.");
    graphics.add_enum_option(terrain_distance_id, "Terrain Draw Distance",
        "How far a stage's terrain can be seen. Most stages show all of theirs already. Some end it early, in fog, "
        "which moves back with it.<br/><br/>"
        "<b>Far</b>: twice as far.<br/>"
        "<b>Farthest</b>: as far as the open stages.<br/><br/>"
        "Netplay uses the host's setting.",
        object_distance_options, 0);
    graphics.add_enum_option(object_distance_id, "Object Draw Distance",
        "How far away items, enemies, trees and other objects appear. <recomp-color primary>Far</recomp-color> is twice "
        "the game's own distance and <recomp-color primary>Farthest</recomp-color> as far as the level can be seen. The "
        "ones further than the game's own distance stand still until you come nearer, so it plays the same. "
        "Online, the host's setting is used.",
        object_distance_options, 0);
    graphics.add_enum_option(picture_scaling_id, "Picture Scaling",
        "How the finished picture is fitted to the window. It shows most at a low resolution. "
        "<recomp-color primary>Sharp</recomp-color> has hard pixels of uneven size, <recomp-color primary>Smooth</recomp-color> "
        "is soft, and <recomp-color primary>Mixed</recomp-color> has pixels of even size.",
        picture_scaling_options, 2);
    graphics.add_bool_option(fxaa_id, "FXAA",
        "Smooths jagged edges in the finished picture. It costs less than MSAA, but softens the picture a little. "
        "The CRT screen filter doesn't use it.");
    graphics.add_enum_option(sharpen_id, "Sharpen",
        "Makes fine detail stand out more. Only without a screen filter.", bloom_options, 0);
    graphics.add_enum_option(screen_filter_id, "Screen Filter", "", screen_filter_options, 0);
    graphics.add_enum_option(bloom_id, "Bloom", "", bloom_options, 0);
    graphics.add_enum_option(vignette_id, "Vignette", "Darkens the picture toward its corners.", bloom_options, 0);
    graphics.add_number_option(brightness_id, "Brightness", "How bright the picture is.", 50, 150, 1, 0, true, 100);
    graphics.add_number_option(contrast_id, "Contrast", "How far apart dark and light are.", 50, 150, 1, 0, true, 100);
    graphics.add_number_option(gamma_id, "Gamma", "Higher makes dark places lighter without changing black or white.", 50, 200, 1, 0, true, 100);
    graphics.add_number_option(saturation_id, "Saturation", "How strong the colors are. 0% is black and white.", 0, 200, 1, 0, true, 100);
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

    namespace options = recompui::config::graphics::options;
    recompui::config::set_option_order(recompui::config::graphics::id, {
        // The window and what's in it.
        options::wm_option, options::res_option, options::ds_option, options::ar_option, options::hr_option,
        options::rr_option, options::rr_manual_value, show_fps_id, terrain_distance_id, object_distance_id,
        // How clean the picture is.
        options::msaa_option, fxaa_id, texture_filtering_id, art_2d_id, smooth_menus_id, smooth_hud_id, picture_scaling_id, sharpen_id, texture_packs_id,
        // How it looks.
        screen_filter_id, bloom_id, vignette_id, brightness_id, contrast_id, gamma_id, saturation_id,
        // What draws it.
        options::api_option, options::hpfb_option, "gpu_driver",
        "frame_generation", "lsfg_multiplier", "lsfg_quality",
    });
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

bool bmh::config::get_show_fps() {
    return graphics_options_added && std::get<bool>(recompui::config::get_graphics_config().get_option_value(show_fps_id));
}

uint32_t bmh::config::get_object_distance() {
    if (const SharedSettings* s = shared_settings_in_use()) {
        return s->object_distance;
    }
    return graphics_options_added ? std::min(enum_value(object_distance_id), 2u) : 0;
}

uint32_t bmh::config::get_terrain_distance() {
    if (const SharedSettings* s = shared_settings_in_use()) {
        return s->terrain_distance;
    }
    return graphics_options_added ? std::min(enum_value(terrain_distance_id), 2u) : 0;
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
    if (!graphics_options_added) {
        return;
    }
    static constexpr float sharpen[3] = { 0.0f, 0.2f, 0.45f };
    static constexpr float vignette[3] = { 0.0f, 0.15f, 0.3f };
    RT64::PictureSettings picture;
    picture.fxaa = std::get<bool>(recompui::config::get_graphics_config().get_option_value(fxaa_id));
    picture.sharpen = sharpen[std::min(enum_value(sharpen_id), 2u)];
    picture.vignette = vignette[std::min(enum_value(vignette_id), 2u)];
    picture.brightness = percent_value(brightness_id);
    picture.contrast = percent_value(contrast_id);
    picture.gamma = percent_value(gamma_id);
    picture.saturation = percent_value(saturation_id);
    RT64::setPictureSettings(picture);
    RT64::setSmoothTextures(enum_value(texture_filtering_id) == 1);
    RT64::setSmoothRects(std::get<bool>(recompui::config::get_graphics_config().get_option_value(smooth_hud_id)),
        std::get<bool>(recompui::config::get_graphics_config().get_option_value(smooth_menus_id)));
    RT64::setUpscale2D(static_cast<RT64::UserConfiguration::Upscale2D>(std::min(enum_value(art_2d_id), 2u)));
    RT64::setPictureScaling(static_cast<RT64::UserConfiguration::Filtering>(std::min(enum_value(picture_scaling_id), 2u)));
}
