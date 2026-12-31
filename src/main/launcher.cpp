// The launcher menu: Load ROM (or Change ROM) takes any supported version's
// ROM (src/main/main.cpp's supported_games). With more than one loaded, a row
// of flags picks the version Start Game and Netplay are for, and the last pick
// is kept in last_version.txt. Then Settings, Add to Steam (src/main/steam_shortcut.cpp),
// About (src/main/about.cpp) and Exit.
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "recompui/recompui.h"
#include "recompui/program_config.h"
#include "base/ui_launcher.h"
#include "elements/ui_button.h"
#include "elements/ui_image.h"
#include "elements/ui_label.h"
#include "recompui/config.h"
#include "util/file.h"
#include "bmh_about.h"
#include "bmh_command_line.h"
#include "bmh_launcher_art.h"
#include "bmh_netplay.h"
#include "bmh_online_menu.h"
#include "bmh_steam.h"

#include "librecomp/game.hpp"
#include "librecomp/mods.hpp"

extern std::vector<recomp::GameEntry> supported_games;

namespace {
    struct RomChoice {
        size_t game_index;
        const char* language;
        const char* version;
    };

    // Flags are listed in this order.
    const RomChoice rom_choices[] = {
        { 0, "USA", "us" },
        { 1, "Japan", "jp" },
        { 2, "Europe", "eu" },
    };

    void build_menu(recompui::LauncherMenu* menu);

    // --- The version to play ----------------------------------------------

    const RomChoice* selected = nullptr; // a loaded one, once the menu is made

    const recomp::GameEntry& selected_game() {
        return supported_games[selected != nullptr ? selected->game_index : 0];
    }

    std::filesystem::path last_version_path() {
        return recompui::file::get_app_folder_path() / "last_version.txt";
    }

    void select_version(const RomChoice* choice, bool keep) {
        selected = choice;
        recompui::update_game_mod_id(selected_game().mod_game_id);
        if (keep) {
            std::ofstream(last_version_path()) << choice->version << "\n";
        }
    }

    // The one picked last, or else the first loaded.
    void select_first_version(const std::vector<const RomChoice*>& loaded) {
        if (std::find(loaded.begin(), loaded.end(), selected) != loaded.end()) {
            return;
        }
        std::string last;
        std::ifstream(last_version_path()) >> last;
        selected = loaded.empty() ? nullptr : loaded[0];
        for (const RomChoice* choice : loaded) {
            if (last == choice->version) {
                selected = choice;
            }
        }
    }

    struct FlagButton {
        const RomChoice* choice;
        recompui::Button* button;
        recompui::Image* flag;
    };
    std::vector<FlagButton> flag_buttons;

    void show_selected_flag() {
        for (const FlagButton& entry : flag_buttons) {
            const bool on = entry.choice == selected;
            entry.button->apply_button_style(on ? recompui::ButtonStyle::Primary : recompui::ButtonStyle::Basic);
            entry.flag->set_opacity(on ? 1.0f : 0.55f);
        }
    }

    void add_flags(recompui::GameOptionsMenu* options, const std::vector<const RomChoice*>& loaded) {
        flag_buttons.clear();
        if (loaded.size() < 2) {
            return;
        }
        recompui::ContextId context = recompui::get_current_context();
        recompui::Element* row = context.create_element<recompui::Element>(options, 0, "div", false);
        row->set_display(recompui::Display::Flex);
        row->set_flex_direction(recompui::FlexDirection::Row);
        row->set_justify_content(recompui::JustifyContent::Center);
        row->set_gap(12.0f);
        row->set_margin_top(6.0f);
        row->set_margin_bottom(6.0f);
        row->set_as_navigation_container(recompui::NavigationType::Horizontal);
        for (const RomChoice* choice : loaded) {
            recompui::Button* button = context.create_element<recompui::Button>(row, choice->language, recompui::ButtonStyle::Basic, recompui::ButtonSize::Large);
            button->set_flex_direction(recompui::FlexDirection::RowReverse); // the flag before the name
            button->set_gap(14.0f);
            recompui::Image* flag = context.create_element<recompui::Image>(button, bmh::launcher_art::flag(choice->version));
            flag->set_width(54.0f);
            flag->set_height(36.0f);
            button->add_pressed_callback([choice] {
                select_version(choice, true);
                show_selected_flag();
            });
            flag_buttons.push_back({ choice, button, flag });
        }
        show_selected_flag();
    }

    // Add to Steam closes Steam first when it's running, which takes a few
    // seconds: that runs on its own thread, and the launcher's update callback
    // shows the outcome.
    enum class SteamJob { Idle, Running, Done };
    std::atomic<SteamJob> steam_job{ SteamJob::Idle };
    std::mutex steam_job_mutex;
    bmh::steam::Result steam_job_result;

    void show_steam_result(const bmh::steam::Result& result) {
        if (!result.ok) {
            recompui::open_info_prompt("Add to Steam", result.error, "OK", nullptr);
            return;
        }
        recompui::open_choice_prompt(
            "Add to Steam",
            std::string(result.added ? "Bomberman Hero Recompiled was added to your Steam library" : "Bomberman Hero Recompiled's Steam shortcut was updated") +
                " as a non-Steam game" + (result.art > 0 ? ", with its artwork" : "") + ". Open Steam now?",
            "Open Steam", "Not now",
            [] { bmh::steam::open_steam(); }, nullptr,
            recompui::ButtonStyle::Success, recompui::ButtonStyle::Tertiary, false);
    }

    void add_to_steam(bmh::steam::Location location, bool close_first) {
        steam_job = SteamJob::Running;
        std::thread([location, close_first] {
            bmh::steam::Result result;
            if (close_first && !bmh::steam::close_steam_and_wait(20)) {
                result.error = "Steam didn't close. Close it yourself (Steam > Exit) and try again.";
            }
            else {
                result = bmh::steam::add_shortcut(location);
            }
            {
                std::lock_guard lock{ steam_job_mutex };
                steam_job_result = result;
            }
            steam_job = SteamJob::Done;
        }).detach();
    }

    void on_add_to_steam() {
        if (steam_job != SteamJob::Idle) {
            return;
        }
        if (bmh::steam::started_from_steam()) {
            recompui::open_info_prompt("Add to Steam", "The game was started from Steam, so it's in your library already.", "OK", nullptr);
            return;
        }
        std::optional<bmh::steam::Location> location = bmh::steam::locate();
        if (!location) {
            recompui::open_info_prompt("Add to Steam", "Steam wasn't found on this computer.", "OK", nullptr);
            return;
        }
        if (bmh::steam::steam_running()) {
            recompui::open_choice_prompt(
                "Add to Steam",
                "Steam has to be closed while the game is added (it rewrites its list of games when it exits). "
                "Close Steam now? It can be opened again afterwards.",
                "Close Steam", "Cancel",
                [location] {
                    recompui::open_notification("Add to Steam", "Closing Steam...");
                    add_to_steam(*location, true);
                }, nullptr,
                recompui::ButtonStyle::Success, recompui::ButtonStyle::Tertiary, false);
            return;
        }
        add_to_steam(*location, false);
    }

    // The game the Netplay screen is for: the picked version's, or the one
    // --game or --rom says.
    std::u8string netplay_game_id() {
        const std::string& picked = bmh::command_line::netplay_start().game;
        for (const recomp::GameEntry& game : supported_games) {
            if (std::string(game.game_id.begin(), game.game_id.end()) == picked) {
                return game.game_id;
            }
        }
        return selected_game().game_id;
    }

    void update_menu(recompui::LauncherMenu*) {
        bmh::launcher_art::update();
        bmh::online_menu::update();
        // --netplay, --host, --join: the Netplay screen once the launcher is up.
        static int frames_to_netplay = 30;
        const bmh::command_line::NetplayStart& cli = bmh::command_line::netplay_start();
        if (cli.open && frames_to_netplay > 0 && --frames_to_netplay == 0) {
            if (!cli.join.empty()) {
                bmh::online_menu::open_and_join(netplay_game_id(), cli.join);
            }
            else if (cli.host) {
                bmh::online_menu::open_and_host(netplay_game_id());
            }
            else {
                bmh::online_menu::open(netplay_game_id());
            }
        }
        if (steam_job == SteamJob::Done) {
            bmh::steam::Result result;
            {
                std::lock_guard lock{ steam_job_mutex };
                result = steam_job_result;
            }
            steam_job = SteamJob::Idle;
            show_steam_result(result);
        }
    }

    // The frontend's title, placed by build_menu with the options under it.
    recompui::Element* title_wrapper = nullptr;

    void place_title(recompui::LauncherMenu* menu) {
        if (title_wrapper != nullptr) {
            return;
        }
        bmh::launcher_art::init(menu);
        menu->remove_default_title();
        recompui::ContextId context = recompui::get_current_context();
        recompui::Element* wrapper = context.create_element<recompui::Element>(menu, 0, "div", false);
        title_wrapper = wrapper;
        wrapper->set_position(recompui::Position::Absolute);
        wrapper->set_left(50.0f, recompui::Unit::Percent);
        wrapper->set_translate_2D(-50.0f, -50.0f, recompui::Unit::Percent);
        wrapper->set_width_auto();
        wrapper->set_height_auto();
        recompui::Label* title = context.create_element<recompui::Label>(wrapper, "Millian Hero", recompui::theme::Typography::Header1);
        title->set_color(recompui::theme::color::Primary);
    }

    void start_game(const recomp::GameEntry& game) {
        recompui::update_game_mod_id(game.mod_game_id);
        if (recomp::mods::game_mode_count(game.mod_game_id, false) > 0) {
            recompui::get_launcher_menu()->show_game_mode_menu(game.game_id, game.display_name, game.thumbnail_bytes);
        }
        else {
            recomp::start_game(game.game_id, {});
            recompui::hide_all_contexts();
        }
    }

    // Stores the ROM under whichever supported game it matches.
    void load_rom() {
        recompui::file::open_file_dialog([](bool success, const std::filesystem::path& path) {
            if (!success) {
                return;
            }
            bool right_game_wrong_version = false;
            for (const recomp::GameEntry& game : supported_games) {
                switch (recomp::select_rom(path, game.game_id)) {
                    case recomp::RomValidationError::Good: {
                        // The runtime only checks stored ROMs at startup.
                        recomp::check_all_stored_roms();
                        for (const RomChoice& choice : rom_choices) {
                            if (&supported_games[choice.game_index] == &game) {
                                select_version(&choice, true);
                            }
                        }
                        recompui::ContextId context = recompui::get_launcher_context_id();
                        bool opened = context.open_if_not_already();
                        build_menu(recompui::get_launcher_menu());
                        if (opened) {
                            context.close();
                        }
                        return;
                    }
                    case recomp::RomValidationError::FailedToOpen:
                        recompui::message_box("Failed to open ROM file.");
                        return;
                    case recomp::RomValidationError::NotARom:
                        recompui::message_box("This is not a valid ROM file.");
                        return;
                    case recomp::RomValidationError::IncorrectVersion:
                        right_game_wrong_version = true;
                        break;
                    default:
                        break;
                }
            }
            if (right_game_wrong_version) {
                recompui::message_box(
                    "This ROM is Bomberman Hero, but not a supported version or dump of it.\n"
                    "Supported: the USA, European and Japanese (Mirian Oujo o Sukue!) releases, "
                    "as unmodified dumps.");
            }
            else {
                recompui::message_box("This ROM is not Bomberman Hero.");
            }
        });
    }

    void build_menu(recompui::LauncherMenu* menu) {
        place_title(menu);
        // BMH_NETPLAY's session began before the UI was up.
        if (bmh::netplay::active()) {
            bmh::online_menu::use_session_menu();
        }
        std::vector<const RomChoice*> loaded;
        for (const RomChoice& choice : rom_choices) {
            if (recomp::is_rom_valid(supported_games[choice.game_index].game_id)) {
                loaded.push_back(&choice);
            }
        }

        select_first_version(loaded);
        const recomp::GameEntry& menu_game = selected_game();
        recompui::GameOptionsMenu* options = menu->init_game_options_menu(
            menu_game.game_id, menu_game.mod_game_id, "Bomberman Hero", menu_game.thumbnail_bytes, recompui::GameOptionsMenuLayout::Center);
        // Made as the menu's start option, which the launcher focuses when it
        // shows; its callback is replaced with ours.
        if (loaded.empty()) {
            options->add_start_game_or_load_rom_option("Load ROM", "Load ROM")->set_callback(load_rom);
        }
        else {
            options->add_start_game_or_load_rom_option("Start Game", "Start Game")->set_callback([] { start_game(selected_game()); });
            // Co-op online, on the picked version (both players need the same one).
            options->add_option("Netplay", [] { bmh::online_menu::open(selected_game().game_id); });
            add_flags(options, loaded);
            // A ROM loaded later takes the place of the one before it of its kind.
            options->add_option(loaded.size() < std::size(rom_choices) ? "Load Another ROM" : "Change ROM", load_rom);
        }

        // Controls and Mods are tabs of Settings.
        options->add_option("Settings", [] {
            recompui::update_game_mod_id(selected_game().mod_game_id);
            recompui::config::set_tab(recompui::config::general::id);
            recompui::hide_all_contexts();
            recompui::config::open();
        });
#if !defined(__ANDROID__)
        options->add_option("Add to Steam", on_add_to_steam);
#endif
        options->add_option("About", bmh::open_about);
        options->add_exit_option();

        // The title and the options under it, centred together in the window
        // (in percent of its height: an option row is about 7%), the options
        // no wider than their longest name.
        constexpr float title_height = 7.5f, gap = 6.0f, row_height = 7.05f, flags_height = 8.8f;
#if defined(__ANDROID__)
        size_t rows = loaded.empty() ? 4 : 6; // Start, Netplay, Load/Change ROM, Settings, About, Exit
#else
        size_t rows = loaded.empty() ? 5 : 7; // Start, Netplay, Load/Change ROM, Settings, Add to Steam, About, Exit
#endif
        float block = title_height + gap + row_height * rows + (flag_buttons.empty() ? 0.0f : flags_height);
        float top = 50.0f - block / 2.0f;
        title_wrapper->set_top(top + title_height / 2.0f, recompui::Unit::Percent);
        options->set_bottom(100.0f - (top + block), recompui::Unit::Percent);
        options->set_width(600.0f, recompui::Unit::Dp);
    }
}

namespace bmh {
    void register_launcher() {
        recompui::register_launcher_init_callback(build_menu);
        recompui::register_launcher_update_callback(update_menu);
    }
}
