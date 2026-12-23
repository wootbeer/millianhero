// The Japanese version with the USA version's English text: while the
// Japanese version runs, what holds its text is replaced by the USA
// version's, read from the USA ROM the player installed beside it (both ROMs
// are needed). Nothing of either ROM is in this project.
//
// How each kind of text works: STATUS.md, "The Japanese version with English
// text".
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <vector>

#include "librecomp/addresses.hpp"
#include "librecomp/game.hpp"
#include "recomp.h"

#include "bmh_config.h"
#include "bmh_debug_log.h"
#include "bmh_english_text.h"
#include "bmh_recomp_hooks.h"
#include "bmh_versions.h"

namespace {
    std::mutex rom_mutex;
    std::vector<uint8_t> us_rom; // big-endian, as installed; kept once it's found

    uint32_t rom_word(const std::vector<uint8_t>& rom, uint32_t at) {
        return (uint32_t)rom[at] << 24 | (uint32_t)rom[at + 1] << 16 | (uint32_t)rom[at + 2] << 8 | rom[at + 3];
    }

    const std::vector<uint8_t>& usa_rom() {
        std::lock_guard lock{ rom_mutex };
        if (us_rom.empty()) { // it may be installed while the launcher is open
            std::ifstream f(recomp::get_config_path() / "bmh.n64.us.1.0.z64", std::ios::binary);
            if (f) {
                us_rom.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
            }
            // The launcher checks a ROM as it's installed; this, that it's
            // still that one (its size and header checksum).
            if (us_rom.size() != 0xC00000 || rom_word(us_rom, 0x10) != 0x4446FDD6 || rom_word(us_rom, 0x14) != 0xE3788208) {
                us_rom.clear();
            }
            if (bmh::debug_log_enabled()) {
                std::fprintf(stderr, "[BMH TEXT] USA ROM %s (%zu bytes)\n", us_rom.empty() ? "not found" : "found", us_rom.size());
            }
        }
        return us_rom;
    }

    uint32_t read32(uint8_t* rdram, uint32_t addr) {
        return *reinterpret_cast<uint32_t*>(rdram + (addr - 0x80000000u));
    }

    void write32(uint8_t* rdram, uint32_t addr, uint32_t value) {
        *reinterpret_cast<uint32_t*>(rdram + (addr - 0x80000000u)) = value;
    }

    // `size` bytes of the USA ROM to RAM.
    void copy_rom(uint8_t* rdram, const std::vector<uint8_t>& us, uint32_t from, uint32_t to, uint32_t size) {
        for (uint32_t i = 0; i < size; i++) {
            rdram[((to + i) - 0x80000000u) ^ 3] = us[from + i];
        }
    }

    // The same, to memory of its own past the game's (0 if there's none).
    uint32_t copy_rom_to_heap(uint8_t* rdram, const std::vector<uint8_t>& us, uint32_t from, uint32_t size) {
        uint8_t* buffer = static_cast<uint8_t*>(recomp::alloc(rdram, size));
        if (buffer == nullptr) {
            return 0;
        }
        const uint32_t addr = 0x80000000u + (uint32_t)(buffer - rdram);
        copy_rom(rdram, us, from, addr, size);
        return addr;
    }

    // --- Files ------------------------------------------------------------

    struct File { uint32_t rom, size; };
    // A Japanese file (by its ROM offset) and the USA version's in its place.
    // The font and the pause menu are loaded by the code itself; the rest
    // come from the sprite data, below, as it's loaded.
    struct Swap { uint32_t jp_size; File us; };
    std::map<uint32_t, Swap> swaps = {
        { 0x64D4A0, { 0x3D50, { 0x64C3C0, 0x28A0 } } }, // the font, before each scene
        { 0x6511F0, { 0x3E20, { 0x64EC60, 0x3F20 } } }, // the pause menu, before each stage
    };

    // The menus' sprite data: what each sprite is made of, and for each
    // picture its file (where it starts and ends in the ROM) and where the
    // parts are in it. The two versions' are alike but for these numbers,
    // the USA version's having two pieces the Japanese one doesn't.
    constexpr uint32_t kSpritesRam = 0x80320000;
    constexpr File kJpSprites = { 0x149EC0, 0x4930 }, kUsSprites = { 0x147BB0, 0x4990 };
    constexpr uint32_t kNowhere = 0xFFFFFFFFu;

    // Where a byte of the USA sprite data is in the Japanese one.
    constexpr uint32_t jp_sprite_at(uint32_t us_at) {
        if (us_at < 0x1484) {
            return us_at;
        }
        if (us_at < 0x1508) {
            return kNowhere; // a screen only the USA version has
        }
        return us_at < 0x17A4 ? us_at - 0x84 : us_at - 0x60;
    }

    void replace_sprites(uint8_t* rdram, const std::vector<uint8_t>& us) {
        if (us.size() < (size_t)kUsSprites.rom + kUsSprites.size) {
            return;
        }
        auto is_file = [](uint32_t w) { return w >= 0x600000 && w < 0xC00000; };
        auto us_word = [&](uint32_t at) { return rom_word(us, kUsSprites.rom + at); };
        for (uint32_t at = 0; at < kUsSprites.size; at += 4) {
            const uint32_t to = jp_sprite_at(at);
            if (to == kNowhere) {
                continue;
            }
            const uint32_t jp = read32(rdram, kSpritesRam + to), w = us_word(at);
            if (is_file(jp)) {
                // The game goes on loading its own file, which is replaced
                // once it's in memory.
                const uint32_t jp_end = read32(rdram, kSpritesRam + to + 4), us_end = us_word(at + 4);
                if (is_file(jp_end) && jp_end > jp && us_end > w && us_end <= us.size()) {
                    swaps[jp] = { jp_end - jp, { w, us_end - w } };
                    at += 4;
                }
                continue;
            }
            uint32_t value = w;
            if (w >= kSpritesRam && w < kSpritesRam + kUsSprites.size) {
                const uint32_t target = jp_sprite_at(w - kSpritesRam);
                if (target == kNowhere) {
                    continue;
                }
                value = kSpritesRam + target;
            }
            write32(rdram, kSpritesRam + to, value);
        }
        if (bmh::debug_log_enabled()) {
            std::fprintf(stderr, "[BMH TEXT] sprite data: the USA version's, %zu files\n", swaps.size());
        }
    }

    // --- The menus' messages ----------------------------------------------

    // Four menus' messages, each menu's packed in its overlay (glyph numbers,
    // -1 ending each), and drawn by number at an x of its own.
    struct Messages { uint32_t jp_table, us_rom; uint32_t copy; };
    Messages messages[] = {
        { 0x803361BC, 0x14C540 + 0x61BC, 0 },
        { 0x803332B0, 0x153B70 + 0x32B0, 0 }, // the file select
        { 0x80331850, 0x15A7D0 + 0x1850, 0 },
        { 0x80332D54, 0x15C0D0 + 0x2D44, 0 },
    };
    constexpr uint32_t kMessagesSize = 0x800; // more than any of them has

    struct MessageX { uint32_t jp_table; int32_t message, us_x; };
    constexpr MessageX kMessageX[] = {
        { 0x803361BC, 0, 0x78 }, { 0x803361BC, 1, 0x5C },
        { 0x803332B0, 0, 0x6C }, { 0x803332B0, 1, 0x5C }, { 0x803332B0, 2, 0x74 }, { 0x803332B0, 3, 0x60 },
        { 0x803332B0, 4, 0x38 }, { 0x803332B0, 5, 0x5C }, { 0x803332B0, 6, 0x5C },
        { 0x80331850, 0, 0x5C }, { 0x80331850, 1, 0x5C },
    };

    // --- The game's string tables -----------------------------------------

    // The USA version's main segment: where its data is in the ROM.
    constexpr uint32_t kUsGameRom = 0x4DFF0, kUsGameRam = 0x8005BAD0;

    // Tables of pointers to strings (glyph numbers) in the main segment's
    // data: each Japanese table and its USA twin, with as many entries.
    struct TextTable { uint32_t jp_table, us_table, count; };
    constexpr TextTable kTables[] = {
        { 0x80102630, 0x8010289C, 7 },
        { 0x80103A9C, 0x80103CDC, 6 },
        { 0x80104524, 0x80104A14, 84 },
        { 0x80106618, 0x80106CFC, 41 },
        { 0x8010FA10, 0x80110D4C, 233 },
    };

    // Points the Japanese tables at copies of the USA strings. Each table's
    // strings lie together right before it, so they're copied as one block.
    void replace_tables(uint8_t* rdram, const std::vector<uint8_t>& us) {
        auto rom_at = [](uint32_t ram) { return ram - kUsGameRam + kUsGameRom; };
        uint32_t replaced = 0;
        for (const TextTable& t : kTables) {
            if (us.size() < (size_t)rom_at(t.us_table) + 4 * t.count) {
                return;
            }
            uint32_t first = t.us_table;
            bool sound = true;
            for (uint32_t i = 0; i < t.count; i++) {
                const uint32_t s = rom_word(us, rom_at(t.us_table + 4 * i));
                sound = sound && s >= kUsGameRam && s < t.us_table;
                first = std::min(first, s);
            }
            const uint32_t copy = sound ? copy_rom_to_heap(rdram, us, rom_at(first), t.us_table - first) : 0;
            if (copy == 0) {
                continue;
            }
            for (uint32_t i = 0; i < t.count; i++) {
                write32(rdram, t.jp_table + 4 * i, copy + rom_word(us, rom_at(t.us_table + 4 * i)) - first);
            }
            replaced += t.count;
        }
        if (bmh::debug_log_enabled()) {
            std::fprintf(stderr, "[BMH TEXT] %u strings from the USA ROM\n", replaced);
        }
    }

    // --- The sound test ----------------------------------------------------

    // Its names are strings in the options' overlay: the songs', then the
    // sound effects'. The Japanese version lists 11 of the USA version's 32
    // songs, so each takes the name of the USA entry with the same song
    // number, and keeps its own place in the list as the number shown. The
    // sound effects are the same.
    constexpr File kJpOptions = { 0x15DE50, 0x3D30 }, kUsOptions = { 0x15C0D0, 0x4490 };
    constexpr uint32_t kOptionsRam = 0x80330000;
    constexpr uint32_t kJpNames = 0x3A7C, kUsNames = 0x416C, kUsNamesFirst = 0x2E44;
    constexpr uint32_t kJpSongIds = 0x3D24, kUsSongIds = 0x4468;
    constexpr uint32_t kJpSongs = 11, kUsSongs = 32, kEffects = 127;
    uint32_t names_copy = 0;

    void copy_sound_names(uint8_t* rdram, const std::vector<uint8_t>& us) {
        if (names_copy == 0) {
            names_copy = copy_rom_to_heap(rdram, us, kUsOptions.rom + kUsNamesFirst, kUsNames - kUsNamesFirst);
        }
    }

    void replace_sound_names(uint8_t* rdram, const std::vector<uint8_t>& us) {
        if (names_copy == 0) {
            return;
        }
        auto us_name = [&](uint32_t i) {
            return names_copy + rom_word(us, kUsOptions.rom + kUsNames + 4 * i) - (kOptionsRam + kUsNamesFirst);
        };
        const uint32_t table = kOptionsRam + kJpNames;
        for (uint32_t i = 0; i < kJpSongs; i++) {
            const uint8_t song = rdram[((kOptionsRam + kJpSongIds + i) - 0x80000000u) ^ 3];
            for (uint32_t k = 0; k < kUsSongs; k++) {
                if (us[kUsOptions.rom + kUsSongIds + k] == song) {
                    // The number's two digits: the USA string's first two
                    // letters, the Japanese one's second and third.
                    const uint32_t from = read32(rdram, table + 4 * i) + 2, to = us_name(k);
                    for (uint32_t b = 0; b < 4; b++) {
                        rdram[((to + b) - 0x80000000u) ^ 3] = rdram[((from + b) - 0x80000000u) ^ 3];
                    }
                    write32(rdram, table + 4 * i, to);
                    break;
                }
            }
        }
        for (uint32_t i = 0; i < kEffects; i++) {
            write32(rdram, table + 4 * (kJpSongs + i), us_name(kUsSongs + i));
        }
    }

    // Decided as the game starts, and kept while it runs: what's on screen
    // and in memory can't change halfway. Only the game's thread uses it.
    bool on = false;

    // As the game's main segment loads, so before anything is drawn.
    void decide() {
        on = bmh::running_version() == bmh::Version::JP && bmh::config::get_english_text() && !usa_rom().empty();
    }

    // Every menu's messages at once: in netplay each PC must take its memory
    // in the same order.
    void copy_messages(uint8_t* rdram, const std::vector<uint8_t>& us) {
        for (Messages& m : messages) {
            if (m.copy == 0) {
                m.copy = copy_rom_to_heap(rdram, us, m.us_rom, kMessagesSize);
            }
        }
    }
}

extern "C" int bmh_english_text(void) {
    return on ? 1 : 0;
}

bool bmh::english_text::available() {
    return !usa_rom().empty();
}

extern "C" int32_t bmh_english_line_time(int32_t line, int32_t jp_time) {
    // How long each of the story's lines shows: with the string itself in the
    // Japanese version, in a table before the strings' in the USA one.
    constexpr uint32_t kTimes = 0x80110B78 - kUsGameRam + kUsGameRom;
    if (!bmh_english_text() || line < 0 || line >= 233 || usa_rom().size() < (size_t)kTimes + 2 * 233) {
        return jp_time;
    }
    const std::vector<uint8_t>& us = usa_rom();
    return (int16_t)(us[kTimes + 2 * line] << 8 | us[kTimes + 2 * line + 1]);
}

extern "C" void bmh_english_letter(uint64_t* s, uint64_t* t) {
    // From the letter's place in the Japanese font (16 by 16, 16 to a row)
    // to its number, and to its place in the USA font (8 by 16, 32 to a row).
    if (bmh_english_text()) {
        const uint32_t letter = (uint32_t)*t + ((uint32_t)*s >> 4);
        *s = (letter & 0x1F) << 3;
        *t = (letter >> 5) << 4;
    }
}

void bmh::english_text::segment_loaded(uint8_t* rdram, uint32_t rom, uint32_t ram, uint32_t size) {
    constexpr uint32_t kJpGameRom = 0x4DE90;
    if (rom == kJpGameRom) {
        decide();
    }
    if (!on) {
        return;
    }
    const std::vector<uint8_t>& us = usa_rom();
    if (rom == kJpGameRom) {
        replace_tables(rdram, us);
        copy_messages(rdram, us);
        copy_sound_names(rdram, us);
        return;
    }
    if (rom == kJpOptions.rom && size == kJpOptions.size && ram == kOptionsRam) {
        replace_sound_names(rdram, us);
        return;
    }
    if (rom == kJpSprites.rom && size == kJpSprites.size && ram == kSpritesRam) {
        replace_sprites(rdram, us);
        return;
    }
    const auto s = swaps.find(rom);
    if (s == swaps.end() || (size != s->second.jp_size && size != s->second.us.size) || us.size() < (size_t)s->second.us.rom + s->second.us.size) {
        return;
    }
    copy_rom(rdram, us, s->second.us.rom, ram, s->second.us.size);
    if (bmh::debug_log_enabled()) {
        std::fprintf(stderr, "[BMH TEXT] ROM 0x%06X at 0x%08X: the USA version's 0x%06X instead\n", rom, ram, s->second.us.rom);
    }
}

extern "C" uint32_t bmh_english_file_end(uint32_t start, uint32_t end) {
    // The game takes memory for a file by its size before loading it, so for
    // one that's replaced it must be the USA file's.
    if (on) {
        const auto s = swaps.find(start);
        if (s != swaps.end() && s->second.jp_size == end - start) {
            return start + s->second.us.size;
        }
    }
    return end;
}

extern "C" void bmh_english_message(uint8_t* rdram, int32_t message, uint64_t* x, uint64_t* table) {
    (void)rdram;
    if (!on) {
        return;
    }
    const uint32_t jp_table = (uint32_t)*table;
    for (const Messages& m : messages) {
        if (m.jp_table != jp_table || m.copy == 0) {
            continue;
        }
        *table = (uint64_t)(int64_t)(int32_t)m.copy;
        for (const MessageX& mx : kMessageX) {
            if (mx.jp_table == jp_table && mx.message == message) {
                *x = (uint64_t)mx.us_x;
            }
        }
    }
}

extern "C" void bmh_english_cursor(uint64_t* glyph, uint64_t* x) {
    // The arrow beside a yes/no: another number in the USA font, and the
    // choices are further right.
    if (bmh_english_text() && (uint32_t)*glyph == 0xF6) {
        *glyph = 0x48;
        *x += 0x14;
    }
}
