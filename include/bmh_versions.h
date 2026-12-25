#pragma once
// The game's versions. Each has its own recompiled code
// (RecompiledFuncs/<version>/, from bmh.<version>.toml), compiled with
// recomp_entrypoint renamed to bmh_<version>_entrypoint (CMakeLists.txt) so
// they can share one program.
#include <cstdint>
#include <string_view>

#include "recomp.h"

extern "C" void bmh_us_entrypoint(uint8_t* rdram, recomp_context* ctx);
extern "C" void bmh_jp_entrypoint(uint8_t* rdram, recomp_context* ctx);
extern "C" void bmh_eu_entrypoint(uint8_t* rdram, recomp_context* ctx);

namespace bmh {
    enum class Version { None, US, JP, EU };

    struct VersionInfo {
        Version version;
        const char* game_id;
        const char* tag;  // told to other players: "" is the USA version (netplay)
        const char* name; // "The host plays the ... ROM"
        const char* list_name; // in the public games list
    };
    // In supported_games' order (src/main/main.cpp).
    inline constexpr VersionInfo version_infos[] = {
        { Version::US, "bmh.n64.us.1.0", "", "USA", "USA" },
        { Version::JP, "bmh.n64.jp.1.0", "JP", "Japanese", "JP" },
        { Version::EU, "bmh.n64.eu.1.0", "EU", "European", "EU" },
    };
    // The USA version if there's no such one.
    constexpr const VersionInfo& version_of_id(std::string_view game_id) {
        for (const VersionInfo& v : version_infos) {
            if (game_id == v.game_id) {
                return v;
            }
        }
        return version_infos[0];
    }
    constexpr const VersionInfo& version_of_tag(std::string_view tag) {
        for (const VersionInfo& v : version_infos) {
            if (tag == v.tag) {
                return v;
            }
        }
        return version_infos[0];
    }

    // The version that is running (set when the game starts).
    Version running_version();

    // GameEntry::register_code (lib-patches/N64ModernRuntime/0003): makes the
    // version's code sections the runtime's (src/main/register_overlays.cpp).
    namespace us { void register_code(); }
    namespace jp { void register_code(); }
    namespace eu { void register_code(); }

    // The European version is the USA one built for 50 Hz TVs: the same code, and
    // the same variables, those below 0x80140000 (the boot and game segments' own)
    // 16 bytes on (STATUS.md, tools/match_versions.py).
    constexpr uint32_t eu_address(uint32_t us_address) {
        return us_address < 0x80140000u ? us_address + 0x10 : us_address;
    }

    // GameEntry::on_init_callback, once the version's code is set up.
    void on_game_init(uint8_t* rdram, recomp_context* ctx);
}
