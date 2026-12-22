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

#include "librecomp/addresses.hpp"
#include "librecomp/game.hpp"
#include "recomp.h"

#include "bmh_debug_log.h"
#include "bmh_english_text.h"
#include "bmh_recomp_hooks.h"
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

    // The intro's strings, in the game segment (the decomp's Demo_ text):
    // a table of 7 pointers, each to a header (0x0C bytes, the number of
    // lines at 0x08) and 16-bit glyph numbers, -1 ending each line.
    constexpr uint32_t kIntroCount = 7;
    constexpr uint32_t kUsGameRom = 0x4DFF0, kUsGameRam = 0x8005BAD0;
    constexpr uint32_t kUsIntroTable = 0x8010289C, kJpIntroTable = 0x80102630;
    constexpr uint32_t kJpIntroShown = 0x801334B8; // the string the intro shows (USA 0x801347E8)
    uint32_t jp_intro[kIntroCount] = {};
    uint32_t en_intro[kIntroCount] = {};
    bool intro_ready = false, intro_tried = false;

    uint32_t rom_word(const std::vector<uint8_t>& rom, uint32_t at) {
        return (uint32_t)rom[at] << 24 | (uint32_t)rom[at + 1] << 16 | (uint32_t)rom[at + 2] << 8 | rom[at + 3];
    }

    uint32_t read32(uint8_t* rdram, uint32_t addr) {
        return *reinterpret_cast<uint32_t*>(rdram + (addr - 0x80000000u));
    }

    void write32(uint8_t* rdram, uint32_t addr, uint32_t value) {
        *reinterpret_cast<uint32_t*>(rdram + (addr - 0x80000000u)) = value;
    }

    // Copies the USA version's intro strings beside the game's memory (the
    // runtime's heap, past what the game uses) and notes where each went.
    void prepare_intro(uint8_t* rdram) {
        intro_tried = true;
        const std::vector<uint8_t>& us = usa_rom();
        if (us.empty()) {
            return;
        }
        auto rom_at = [](uint32_t ram) { return ram - kUsGameRam + kUsGameRom; };
        uint32_t start[kIntroCount], size[kIntroCount], total = 0;
        for (uint32_t i = 0; i < kIntroCount; i++) {
            start[i] = rom_at(rom_word(us, rom_at(kUsIntroTable + 4 * i)));
            if (start[i] + 0x0C > us.size()) {
                return;
            }
            // The header's line count, then glyphs up to that many line ends.
            int lines = (int16_t)(us[start[i] + 8] << 8 | us[start[i] + 9]);
            uint32_t at = start[i] + 0x0C;
            while (lines > 0 && at + 2 <= us.size() && at - start[i] < 0x1000) {
                if ((int16_t)(us[at] << 8 | us[at + 1]) == -1) {
                    lines--;
                }
                at += 2;
            }
            if (lines != 0) {
                return;
            }
            size[i] = (at - start[i] + 3) & ~3u;
            total += size[i];
        }
        uint8_t* buffer = static_cast<uint8_t*>(recomp::alloc(rdram, total));
        if (buffer == nullptr) {
            return;
        }
        uint32_t addr = 0x80000000u + (uint32_t)(buffer - rdram);
        for (uint32_t i = 0; i < kIntroCount; i++) {
            jp_intro[i] = read32(rdram, kJpIntroTable + 4 * i);
            en_intro[i] = addr;
            for (uint32_t b = 0; b < size[i]; b++) {
                rdram[((addr + b) - 0x80000000u) ^ 3] = us[start[i] + b];
            }
            addr += size[i];
        }
        intro_ready = true;
        if (bmh::debug_log_enabled()) {
            std::fprintf(stderr, "[BMH TEXT] the intro's %u strings from the USA ROM, 0x%X bytes\n", kIntroCount, total);
        }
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

// At the start of the intro's text drawing (jp_func_8005C15C, bmh.jp.toml):
// the string it's about to draw, when it's one of the Japanese version's own,
// becomes the USA version's.
extern "C" void bmh_english_intro_text(uint8_t* rdram) {
    if (bmh::running_version() != bmh::Version::JP || !wanted()) {
        return;
    }
    if (!intro_tried) {
        prepare_intro(rdram);
    }
    if (!intro_ready) {
        return;
    }
    const uint32_t shown = read32(rdram, kJpIntroShown);
    for (uint32_t i = 0; i < kIntroCount; i++) {
        if (shown == jp_intro[i]) {
            write32(rdram, kJpIntroShown, en_intro[i]);
            static bool logged[kIntroCount] = {};
            if (bmh::debug_log_enabled() && !logged[i]) {
                logged[i] = true;
                std::fprintf(stderr, "[BMH TEXT] the intro's string %u in English\n", i);
            }
            return;
        }
    }
}
