// Texture Filtering, 2D Art, Picture Scaling, Edge Smoothing, Sharpen, Screen Filter,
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
        {4, "xBR", "xBR"},
    };

    const std::string screen_filter_area_id = "screen_filter_area";
    const std::vector<recomp::config::ConfigOptionEnumOption> screen_filter_area_options = {
        {0, "Everything", "Everything"},
        {1, "MenusAndHud", "Menus and HUD"},
    };

    const std::string shadows_id = "shadows"; // RT64::ShadowQuality
    const std::vector<recomp::config::ConfigOptionEnumOption> shadows_options = {
        {0, "Original", "Original"},
        {1, "Smooth", "Smooth"},
        {2, "Soft", "Soft"},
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
    const std::string show_frame_times_id = "show_frame_times";
#if !defined(__ANDROID__)
    const std::string vsync_id = "vsync"; // Android always shows pictures at a refresh.
#endif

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

    const std::string edge_smoothing_id = "edge_smoothing"; // RT64::EdgeSmoothing
    const std::vector<recomp::config::ConfigOptionEnumOption> edge_smoothing_options = {
        {0, "Off", "Off"},
        {1, "FXAA", "FXAA"},
        {2, "SMAA", "SMAA"},
    };

    const std::string color_look_id = "color_look"; // RT64::ColorLook
    const std::vector<recomp::config::ConfigOptionEnumOption> color_look_options = {
        {0, "Off", "Off"},
        {1, "Vivid", "Vivid"},
        {2, "Warm", "Warm"},
        {3, "Cool", "Cool"},
        {4, "Cinematic", "Cinematic"},
        {5, "Muted", "Muted"},
    };

    const std::string texture_enhancement_id = "texture_enhancement"; // RT64::TextureEnhancement
    const std::vector<recomp::config::ConfigOptionEnumOption> texture_enhancement_options = {
        {0, "Off", "Off"},
        {1, "Smooth", "Smooth"},
        {2, "xBR", "xBR"},
    };

    const std::string pixel_lighting_id = "pixel_lighting";
    const std::string auto_resolution_id = "auto_resolution";
    const std::string calm_textures_id = "calm_textures";
    const std::string ambient_occlusion_id = "ambient_occlusion";
    const std::string glow_id = "glow";
    const std::string field_of_view_id = "field_of_view";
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
    graphics.add_bool_option(show_frame_times_id, "Show Frame Times",
        "With <b>Show FPS</b>: how long the processor and the graphics card take for each picture, and how many pictures "
        "a second are left out because there was no time for them.");
#if !defined(__ANDROID__)
    graphics.add_bool_option(vsync_id, "V-Sync",
        "Shows each picture at the screen's next refresh, whole. Turned off, pictures show at once: less input lag, "
        "but a line can run across the picture as it moves. On a G-Sync or FreeSync screen that's often not seen.", true);
#endif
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
    graphics.add_enum_option(edge_smoothing_id, "Edge Smoothing",
        "Smooths jagged edges in the finished picture. It costs less than MSAA, and works with it.<br/><br/>"
        "<b>FXAA</b>: the fastest, but softens the picture a little. The CRT screen filter doesn't use it.<br/>"
        "<b>SMAA</b>: cleaner edges, and the rest of the picture stays sharp.",
        edge_smoothing_options, 0);
    graphics.add_bool_option(auto_resolution_id, "Automatic Resolution",
        "Lowers the resolution while the game takes too long to draw, and raises it again when there's time. "
        "Only when <b>Resolution</b> is set to Auto.");
    graphics.add_bool_option(calm_textures_id, "Calmer Distant Textures",
        "Keeps the ground and walls far away from shimmering as the camera moves. Up close nothing changes.");
    graphics.add_enum_option(texture_enhancement_id, "Texture Enhancement",
        "Redraws the game's own textures at four times their resolution. Texture packs come first where they have one.<br/><br/>"
        "<b>Smooth</b>: clear lines, and no blocks or steps.<br/>"
        "<b>xBR</b>: harder shapes, like a cartoon.",
        texture_enhancement_options, 0);
    graphics.add_bool_option(pixel_lighting_id, "Per-Pixel Lighting",
        "Lights every pixel instead of only the corners of each triangle, so round things look rounder.");
    graphics.add_enum_option(shadows_id, "Shadows",
        "The shadows under Bomberman, enemies and items.<br/><br/>"
        "<b>Smooth</b>: the same shapes with clean edges at any resolution.<br/>"
        "<b>Soft</b>: they fade out toward their edges.",
        shadows_options, 0);
    graphics.add_enum_option(ambient_occlusion_id, "Ambient Occlusion",
        "Soft shadows in corners and where things meet the ground.", bloom_options, 0);
    graphics.add_enum_option(glow_id, "Glow",
        "Explosions and pickups light up the ground and walls around them.", bloom_options, 0);
    graphics.add_number_option(field_of_view_id, "Field of View",
        "How much the camera takes in, in degrees from top to bottom. The game's own is 50. "
        "Higher shows more and makes everything smaller. Netplay always uses 50.", 40, 75, 1, 0, false, 50);
    graphics.add_enum_option(color_look_id, "Color Look",
        "Changes the picture's colors as a whole. Brightness, Contrast, Gamma and Saturation are applied after it.",
        color_look_options, 0);
    graphics.add_enum_option(sharpen_id, "Sharpen",
        "Makes fine detail stand out more. Only without a screen filter.", bloom_options, 0);
    graphics.add_enum_option(screen_filter_id, "Screen Filter",
        "<b>CRT</b>, <b>Scanlines</b> and <b>LCD</b> look like old screens. <b>xBR</b> redraws the N64's pixels with "
        "smooth slopes, and is best with Resolution set to Original.", screen_filter_options, 0);
    graphics.add_enum_option(screen_filter_area_id, "Screen Filter On",
        "<b>Menus and HUD</b> leaves the 3D picture as it is while playing, and filters only the menus, the text and "
        "what's on screen over the stage.", screen_filter_area_options, 0);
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
        // The window and the picture's size.
        options::wm_option, options::res_option, auto_resolution_id, options::ds_option, options::ar_option, options::hr_option,
        // How smoothly it moves.
        options::rr_option, options::rr_manual_value,
#if !defined(__ANDROID__)
        vsync_id,
#endif
        show_fps_id, show_frame_times_id,
        // What the camera sees.
        field_of_view_id, terrain_distance_id, object_distance_id,
        // Edges.
        options::msaa_option, edge_smoothing_id,
        // Textures.
        texture_filtering_id, texture_enhancement_id, calm_textures_id, texture_packs_id,
        // Light and shadow.
        pixel_lighting_id, shadows_id, ambient_occlusion_id, glow_id, bloom_id,
        // Menus and HUD.
        art_2d_id, smooth_menus_id, smooth_hud_id,
        // The finished picture.
        screen_filter_id, screen_filter_area_id, picture_scaling_id, sharpen_id, vignette_id,
        // Its colors.
        color_look_id, brightness_id, contrast_id, gamma_id, saturation_id,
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

bool bmh::config::get_screen_filter_overlay_only() {
    return graphics_options_added && enum_value(screen_filter_area_id) == 1;
}

bool bmh::config::get_show_frame_times() {
    return graphics_options_added && std::get<bool>(recompui::config::get_graphics_config().get_option_value(show_frame_times_id));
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

float bmh::config::get_field_of_view() {
    // The angle ends up in the game's memory, which has to be the same for both players online.
    if (shared_settings_in_use() != nullptr) {
        return 50.0f;
    }
    return graphics_options_added
        ? (float)std::clamp(std::get<double>(recompui::config::get_graphics_config().get_option_value(field_of_view_id)), 40.0, 75.0)
        : 50.0f;
}

uint32_t bmh::config::get_glow() {
    return graphics_options_added ? std::min(enum_value(glow_id), 2u) : 0;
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
    static constexpr float vignette[3] = { 0.0f, 0.075f, 0.15f };
    RT64::PictureSettings picture;
    picture.edgeSmoothing = static_cast<RT64::EdgeSmoothing>(std::min(enum_value(edge_smoothing_id), 2u));
    picture.colorLook = static_cast<RT64::ColorLook>(std::min(enum_value(color_look_id), 5u));
    picture.sharpen = sharpen[std::min(enum_value(sharpen_id), 2u)];
    picture.vignette = vignette[std::min(enum_value(vignette_id), 2u)];
    picture.brightness = percent_value(brightness_id);
    picture.contrast = percent_value(contrast_id);
    picture.gamma = percent_value(gamma_id);
    picture.saturation = percent_value(saturation_id);
    RT64::setPictureSettings(picture);
    static constexpr float occlusion[3] = { 0.0f, 2.4f, 4.8f };
    RT64::setAmbientOcclusion(occlusion[std::min(enum_value(ambient_occlusion_id), 2u)]);
    RT64::setShadowQuality(static_cast<RT64::ShadowQuality>(std::min(enum_value(shadows_id), 2u)));
    RT64::setTextureEnhancement(static_cast<RT64::TextureEnhancement>(std::min(enum_value(texture_enhancement_id), 2u)));
    RT64::setPixelLighting(std::get<bool>(recompui::config::get_graphics_config().get_option_value(pixel_lighting_id)));
    RT64::setCalmTextures(std::get<bool>(recompui::config::get_graphics_config().get_option_value(calm_textures_id)));
    RT64::setAutomaticResolution(std::get<bool>(recompui::config::get_graphics_config().get_option_value(auto_resolution_id)));
#if !defined(__ANDROID__)
    RT64::setVsync(std::get<bool>(recompui::config::get_graphics_config().get_option_value(vsync_id)));
#endif
    RT64::setSmoothTextures(enum_value(texture_filtering_id) == 1);
    RT64::setSmoothRects(std::get<bool>(recompui::config::get_graphics_config().get_option_value(smooth_hud_id)),
        std::get<bool>(recompui::config::get_graphics_config().get_option_value(smooth_menus_id)));
    RT64::setUpscale2D(static_cast<RT64::UserConfiguration::Upscale2D>(std::min(enum_value(art_2d_id), 2u)));
    RT64::setPictureScaling(static_cast<RT64::UserConfiguration::Filtering>(std::min(enum_value(picture_scaling_id), 2u)));
}
