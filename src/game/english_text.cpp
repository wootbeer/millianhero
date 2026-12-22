// The Japanese version with the USA version's English text: while the
// Japanese version runs, files that hold its text and fonts are replaced, as
// they load, by the USA version's matching files, read from the USA ROM the
// player installed beside it (both ROMs are needed). Nothing of either ROM
// is in this project.
//
// Which files: STATUS.md, "The Japanese version with English text".
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <vector>

#include "librecomp/game.hpp"
#include "recomp.h"

#include "bmh_debug_log.h"
#include "bmh_english_text.h"
#include "bmh_versions.h"

namespace {
    // A Japanese file (its ROM offset and size) and the USA version's file
    // in its place.
    struct Swap { uint32_t jp_rom, jp_size, us_rom, us_size; };
    constexpr Swap kSwaps[] = {
        { 0x64D4A0, 0x3D50, 0x64C3C0, 0x28A0 },   // loaded to 0x80383000 before each scene
        { 0xB5B7B0, 0x12D30, 0xB588B0, 0x9620 },  // loaded to 0x8024CD30 at the title
        { 0xB73010, 0x11CE0, 0xB69820, 0x11A40 }, // loaded to 0x80383000 before the area select
        { 0xB84CF0, 0x3250, 0xB7B260, 0x38E0 },   // loaded to 0x80383000 after it
    };

    std::mutex rom_mutex;
    std::vector<uint8_t> us_rom; // big-endian, as installed
    bool us_rom_tried = false;

    const std::vector<uint8_t>& usa_rom() {
        std::lock_guard lock{ rom_mutex };
        if (!us_rom_tried) {
            us_rom_tried = true;
            std::ifstream f(recomp::get_config_path() / "bmh.n64.us.1.0.z64", std::ios::binary);
            if (f) {
                us_rom.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
            }
            if (bmh::debug_log_enabled()) {
                std::fprintf(stderr, "[BMH TEXT] USA ROM %s (%zu bytes)\n", us_rom.empty() ? "not found" : "found", us_rom.size());
            }
        }
        return us_rom;
    }

    bool wanted() {
        // For now a test switch; the option comes once the files are checked.
        static const bool on = std::getenv("BMH_ENGLISH_TEXT") != nullptr;
        return on;
    }
}

void bmh::english_text::segment_loaded(uint8_t* rdram, uint32_t rom, uint32_t ram, uint32_t size) {
    if (bmh::running_version() != bmh::Version::JP || !wanted()) {
        return;
    }
    for (const Swap& s : kSwaps) {
        if (rom != s.jp_rom || size != s.jp_size) {
            continue;
        }
        const std::vector<uint8_t>& us = usa_rom();
        if (us.size() < (size_t)s.us_rom + s.us_size) {
            return;
        }
        for (uint32_t i = 0; i < s.us_size; i++) {
            rdram[((ram + i) - 0x80000000u) ^ 3] = us[s.us_rom + i];
        }
        if (bmh::debug_log_enabled()) {
            std::fprintf(stderr, "[BMH TEXT] ROM 0x%06X at 0x%08X: the USA version's 0x%06X instead\n", rom, ram, s.us_rom);
        }
        return;
    }
}
