// What the Cheats and Hacks tabs do in the game (the tabs themselves:
// src/main/cheats_config.cpp).
//
// The Cheats tab's unlocks change what the game's own checks answer
// (bmh.<version>.toml, "Cheats"), so they never touch the save file: turning
// one off shows the player's own progress again. The Hacks tab runs GameShark
// codes once a frame, with each version's addresses: a code found for one
// version is only listed for the other where the same code was found there
// (tools: the game's code reading the same value, at both versions' addresses).
#include "bmh_cheats.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

#include "recomp.h"

#include "bmh_debug_log.h"
#include "bmh_recomp_hooks.h"
#include "bmh_versions.h"

namespace {
    using bmh::cheats::Cheat;
    using bmh::cheats::Tab;

    // A GameShark code: 80 (write a byte), 81 (write two bytes), D0 (the next
    // line only if the byte is equal), as text pairs "80165243", "0009".
    using CodeText = std::vector<const char*>;

    // The unlocks, which the hooks ask about.
    enum class Unlock {
        None,
        Gossick,
        SliderRace,
        GoldenBomber,
        TreasureHunt,
        AllBombs,
        KeepStats,
        LevelSelect,
    };

    struct Entry {
        Cheat cheat;
        Unlock unlock = Unlock::None;
        // Hacks: each choice's code (choice 1 is codes[0]) per version. A
        // version with no code for a choice leaves it alone.
        std::vector<CodeText> us;
        std::vector<CodeText> jp;
        // Put the bytes back when turned off (flags the game doesn't set
        // itself again, such as Debug Mode).
        bool restore = false;
    };

    const char* usa_only = "<br/><br/>USA and European versions only: no such code was found for the Japanese version.";

    std::string codes_note(const CodeText& us, const CodeText& jp) {
        auto lines = [](const CodeText& text) {
            std::string ret;
            for (size_t i = 0; i + 1 < text.size(); i += 2) {
                if (!ret.empty()) {
                    ret += "<br/>";
                }
                ret += std::string(text[i]) + " " + text[i + 1];
            }
            return ret;
        };
        // The same in Europe unless an address moved.
        bool european = true;
        for (size_t i = 0; i < us.size(); i += 2) {
            const uint32_t addr = 0x80000000u | (uint32_t)(std::strtoul(us[i], nullptr, 16) & 0xFFFFFF);
            european = european && bmh::eu_address(addr) == addr;
        }
        std::string ret = std::string("<br/><br/>GameShark code (USA") + (european ? " and Europe" : "") + "):<br/><b>" + lines(us) + "</b>";
        if (!jp.empty()) {
            ret += "<br/>Japan:<br/><b>" + lines(jp) + "</b>";
        }
        return ret;
    }

    Entry toggle_hack(const char* id, const char* name, const std::string& description, CodeText us, CodeText jp, bool restore = false) {
        Entry e;
        e.cheat = { id, name, description + codes_note(us, jp) + (jp.empty() ? usa_only : ""), Tab::Hacks, {} };
        e.us = { us };
        e.jp = { jp };
        e.restore = restore;
        return e;
    }

    Entry unlock(const char* id, const char* name, const std::string& description, Unlock which) {
        Entry e;
        e.cheat = { id, name, description +
            "<br/><br/>Your save file isn't changed: turning this off shows your own progress again.", Tab::Cheats, {} };
        e.unlock = which;
        return e;
    }

    const std::vector<Entry>& entries() {
        static const std::vector<Entry> list = [] {
            std::vector<Entry> ret;

            // --- Cheats: the game's unlocks ---------------------------------
            {
                Entry e;
                e.cheat = { "level_select", "Level Select",
                    "Opens every planet, area and stage on the world map, Gossick included. Turned on or off, it "
                    "takes effect the next time the map opens."
                    "<br/><br/>Looking around changes nothing in your save file. A stage you <b>clear</b> this way is "
                    "saved like any other: its medal, the stage after it, and where the file continues from.",
                    Tab::Cheats, {} };
                e.unlock = Unlock::LevelSelect;
                ret.push_back(e);
            }
            ret.push_back(unlock("unlock_gossick", "Unlock Gossick",
                "Opens the hidden planet Gossick on the world map, as if you had all 24 Other-Dimension Bombs "
                "and the best medal on every planet from Bomber to Garaden. Garaden must be cleared for the map "
                "to show it.",
                Unlock::Gossick));
            ret.push_back(unlock("unlock_slider_race", "Unlock Slider Race",
                "The first ??? on the Options screen: race a snowman on the Bomber Slider, with the best time "
                "recorded. Normally unlocked by the best medal on 3 planets.",
                Unlock::SliderRace));
            ret.push_back(unlock("unlock_golden_bomber", "Unlock Golden Bomber",
                "The second ??? on the Options screen: a gold card turns Bomberman into Gold Bomberman, and the "
                "best score from three stages is recorded. Normally unlocked by the best medal on 5 planets.",
                Unlock::GoldenBomber));
            ret.push_back(unlock("unlock_treasure_hunt", "Unlock Millian's Treasure Hunt",
                "The third ??? on the Options screen: find the 24 treasures a ship returning from Garaden "
                "scattered around the planets. Normally unlocked by the best medal on every planet, Gossick "
                "included (Japanese version: by clearing Gossick).",
                Unlock::TreasureHunt));
            ret.push_back(unlock("all_bombs", "All Other-Dimension Bombs",
                "The game counts all 24 Other-Dimension Bombs as found, and none of them appear in the stages."
                "<br/><br/>The GameShark code for this (USA: <b>88057495 00FF</b>, <b>88057496 00FF</b>, "
                "<b>88057497 00FF</b>) writes them into the first save file for good.",
                Unlock::AllBombs));
            {
                Entry e;
                e.cheat = { "keep_stats", "Keep Stats Between Sessions (USA, Europe)",
                    "As the Japanese version does: your health, max health, bomb and fire power and gems are "
                    "saved with your file and are back when you load it, instead of starting again from the "
                    "first stage's. Lives aren't kept (the Japanese version doesn't either)."
                    "<br/><br/>USA and European versions only: the Japanese version always does this. A file saved while "
                    "this was off has nothing to load and starts as usual.",
                    Tab::Cheats, {} };
                e.unlock = Unlock::KeepStats;
                ret.push_back(e);
            }

            // --- Hacks: GameShark codes -------------------------------------
            ret.push_back(toggle_hack("infinite_lives", "Infinite Lives", "Keeps your lives at 9.",
                { "80165243", "0009" }, { "8016523D", "0009" }));
            ret.push_back(toggle_hack("infinite_health", "Infinite Health", "Keeps your health full.",
                { "80165244", "0004" }, { "8016523E", "0004" }));
            ret.push_back(toggle_hack("extra_gems", "Extra Gems", "Sets your gems to 75 whenever they are at 0.",
                { "D0165241", "0000", "80165241", "004B" }, { "D016523B", "0000", "8016523B", "004B" }));
            {
                Entry e;
                e.cheat = { "fire_power", "Fire Power",
                    "How far your bombs' blasts reach. Full is the game's highest; Max goes past it and may glitch."
                    "<br/><br/>GameShark code (USA and Europe): <b>80165240 0003</b> (Full), <b>80165240 0008</b> (Max)"
                    "<br/>Japan: <b>8016523A</b>",
                    Tab::Hacks, { "Off", "Full", "Max" } };
                e.us = { { "80165240", "0003" }, { "80165240", "0008" } };
                e.jp = { { "8016523A", "0003" }, { "8016523A", "0008" } };
                ret.push_back(e);
            }
            {
                Entry e;
                e.cheat = { "bomb_power", "Bomb Power",
                    "How many bombs you can have out at once. Full is the game's highest; Max goes past it and may "
                    "glitch."
                    "<br/><br/>GameShark code (USA and Europe): <b>8016523F 0003</b> (Full), <b>8016523F 0008</b> (Max)"
                    "<br/>Japan: <b>80165239</b>",
                    Tab::Hacks, { "Off", "Full", "Max" } };
                e.us = { { "8016523F", "0003" }, { "8016523F", "0008" } };
                e.jp = { { "80165239", "0003" }, { "80165239", "0008" } };
                ret.push_back(e);
            }
            {
                Entry e;
                e.cheat = { "score", "Score",
                    "Keeps the stage's score at this. The best medal takes 10,000 or less on every stage."
                    "<br/><br/>GameShark code (USA and Europe): <b>81177608 ????</b>, a tenth of the score shown"
                    "<br/>Japan: <b>811775F4 ????</b>",
                    Tab::Hacks, { "Off", "5,000", "10,000", "99,990" } };
                e.us = { { "81177608", "01F4" }, { "81177608", "03E8" }, { "81177608", "270F" } };
                e.jp = { { "811775F4", "01F4" }, { "811775F4", "03E8" }, { "811775F4", "270F" } };
                ret.push_back(e);
            }
            // The GameShark codes test the controller's bytes in libultra's PIF
            // RAM buffer (USA D005A455, Japan D005A2F5), which the runtime
            // never fills: it hands the game its controller data directly.
            // These test the game's own copy of player 1's buttons instead
            // (gContCurrButton, 8016E290 in both versions; L is 0020).
            ret.push_back(toggle_hack("moon_jump", "Moon Jump",
                "Hold L to rise, let go to land.<br/><br/>The GameShark code tests the controller at "
                "<b>D005A455</b> (Japan <b>D005A2F5</b>), which this port doesn't fill; the codes below test "
                "the game's own copy of the buttons.",
                { "D016E291", "0020", "81154178", "41CB", "D016E291", "0020", "D0154154", "0000", "80154154", "0040" },
                { "D016E291", "0020", "81154178", "41CB", "D016E291", "0020", "D0154154", "0000", "80154154", "0040" }));
            ret.push_back(toggle_hack("slower_gameplay", "Slower Gameplay", "Slows the game down.",
                { "8016527F", "0003" }, {}, true));
            ret.push_back(toggle_hack("debug_mode", "Debug Mode",
                "The game's own debug mode. Pause in a stage and press L for the debug menu (No Damage, bomb and "
                "fire counts, free movement, instant stage clear); Z + Start in a stage opens the map menu.",
                { "8016E424", "0001" }, { "8016E41B", "0001" }, true));
            ret.push_back(toggle_hack("debug_display", "Debug Display", "The game's debug information on screen.",
                { "8016E3EC", "0001" }, { "8016E3E8", "0001" }, true));
            ret.push_back(toggle_hack("sound_display", "Sound Display", "The game's sound debug information on screen.",
                { "8016E3E4", "0001" }, { "8016E3E0", "0001" }, true));
            ret.push_back(toggle_hack("levitate", "Levitate", "Hold Z to float.",
                { "8016E40C", "0001" }, { "8016E40C", "0001" }, true));
            ret.push_back(toggle_hack("high_jump", "High Jump", "Jump higher.",
                { "8016E328", "0001" }, { "8016E2C8", "0001" }, true));
            {
                Entry e;
                e.cheat = { "test_map", "Test Map",
                    "Any stage you enter is one of the developers' test maps instead: a blank one, or one with "
                    "every Other-Dimension Bomb (7B), a few items and enemies (7C) or every item (7E). Turn it off "
                    "to play the stages again."
                    "<br/><br/>GameShark code (USA): <b>80134801 0000</b>, <b>80134802 0000</b>, <b>80134803 0006</b>, and "
                    "<b>8016E42B 00??</b> for 7B, 7C, 7E<br/>Europe: <b>80134811</b>, <b>80134812</b>, <b>80134813</b>, "
                    "<b>8016E42B</b><br/>Japan: <b>801334D1</b>, <b>801334D2</b>, <b>801334D3</b>, "
                    "<b>8016E423</b>",
                    Tab::Hacks, { "Off", "Blank", "Bombs (7B)", "Items and Enemies (7C)", "All Items (7E)" } };
                e.us = {
                    { "80134801", "0000", "80134802", "0000", "80134803", "0006" },
                    { "80134801", "0000", "80134802", "0000", "80134803", "0006" },
                    { "80134801", "0000", "80134802", "0000", "80134803", "0006" },
                    { "80134801", "0000", "80134802", "0000", "80134803", "0006" },
                };
                e.jp = {
                    { "801334D1", "0000", "801334D2", "0000", "801334D3", "0006" },
                    { "801334D1", "0000", "801334D2", "0000", "801334D3", "0006" },
                    { "801334D1", "0000", "801334D2", "0000", "801334D3", "0006" },
                    { "801334D1", "0000", "801334D2", "0000", "801334D3", "0006" },
                };
                // The 7B, 7C and 7E maps: which map is loaded is chosen once,
                // as the stage is entered (gCurrentLevel, set by func_80069F0C
                // from the planet, area and map above), too soon for a value
                // written once a frame to change it; bmh_cheat_level_chosen
                // sets it there instead. The area is forced too: with only the
                // planet and map, a file past Area 1 crashed.
                e.restore = true;
                ret.push_back(e);
            }
            return ret;
        }();
        return list;
    }

    std::vector<std::atomic<uint32_t>>& wanted() {
        static std::vector<std::atomic<uint32_t>> values(entries().size());
        return values;
    }

    // Netplay: the host's values for the session, in place of this PC's
    // (which stay as they are, for after it).
    std::atomic<bool> session_in_use{ false };
    std::vector<std::atomic<uint32_t>>& session() {
        static std::vector<std::atomic<uint32_t>> values(entries().size());
        return values;
    }

    uint32_t value_of(size_t i) {
        return session_in_use.load() ? session()[i].load() : wanted()[i].load();
    }

    bool unlocked(Unlock which) {
        const std::vector<Entry>& all = entries();
        for (size_t i = 0; i < all.size(); i++) {
            if (all[i].unlock == which) {
                return value_of(i) != 0;
            }
        }
        return false;
    }

    struct Code {
        uint8_t type;
        uint32_t addr;
        uint16_t value;
    };

    std::vector<Code> parse(const CodeText& text) {
        std::vector<Code> ret;
        for (size_t i = 0; i + 1 < text.size(); i += 2) {
            const uint32_t word = (uint32_t)std::strtoul(text[i], nullptr, 16);
            ret.push_back({ (uint8_t)(word >> 24), 0x80000000u | (word & 0xFFFFFF), (uint16_t)std::strtoul(text[i + 1], nullptr, 16) });
        }
        return ret;
    }

    // The game thread's state for each entry.
    struct Applied {
        uint32_t value = 0;
        std::vector<std::vector<Code>> us;
        std::vector<std::vector<Code>> jp;
        std::vector<std::vector<Code>> eu;
        std::unordered_map<uint32_t, uint8_t> saved; // the bytes before, for restore
    };

    std::vector<Applied>& applied() {
        static std::vector<Applied> state = [] {
            std::vector<Applied> ret(entries().size());
            for (size_t i = 0; i < entries().size(); i++) {
                for (const CodeText& text : entries()[i].us) {
                    ret[i].us.push_back(parse(text));
                    // Europe: the USA codes, at its addresses.
                    ret[i].eu.push_back(ret[i].us.back());
                    for (Code& code : ret[i].eu.back()) {
                        code.addr = bmh::eu_address(code.addr);
                    }
                }
                for (const CodeText& text : entries()[i].jp) {
                    ret[i].jp.push_back(parse(text));
                }
            }
            return ret;
        }();
        return state;
    }

    uint8_t read8(uint8_t* rdram, uint32_t addr) {
        return (uint8_t)MEM_B(0, (gpr)(int32_t)addr);
    }

    void write8(uint8_t* rdram, Applied& state, bool restore, uint32_t addr, uint8_t value) {
        if (addr >= 0x80800000u) {
            return;
        }
        if (restore) {
            state.saved.emplace(addr, read8(rdram, addr));
        }
        MEM_B(0, (gpr)(int32_t)addr) = (int8_t)value;
    }

    void run_codes(uint8_t* rdram, Applied& state, bool restore, const std::vector<Code>& codes) {
        for (size_t i = 0; i < codes.size(); i++) {
            const Code& c = codes[i];
            switch (c.type) {
                case 0x80:
                    write8(rdram, state, restore, c.addr, (uint8_t)c.value);
                    break;
                case 0x81:
                    write8(rdram, state, restore, c.addr, (uint8_t)(c.value >> 8));
                    write8(rdram, state, restore, c.addr + 1, (uint8_t)c.value);
                    break;
                case 0xD0:
                    if (read8(rdram, c.addr) != (c.value & 0xFF)) {
                        i++;
                    }
                    break;
            }
        }
    }

    void restore_bytes(uint8_t* rdram, Applied& state) {
        for (auto& [addr, value] : state.saved) {
            MEM_B(0, (gpr)(int32_t)addr) = (int8_t)value;
        }
        state.saved.clear();
    }
}

const std::vector<Cheat>& bmh::cheats::list() {
    static const std::vector<Cheat> list = [] {
        std::vector<Cheat> ret;
        for (const Entry& e : entries()) {
            ret.push_back(e.cheat);
        }
        return ret;
    }();
    return list;
}

void bmh::cheats::set_value(size_t index, uint32_t value) {
    if (index < wanted().size()) {
        wanted()[index].store(value);
    }
}

size_t bmh::cheats::get_values(uint32_t* out, size_t max) {
    const size_t n = std::min(max, wanted().size());
    for (size_t i = 0; i < n; i++) {
        out[i] = wanted()[i].load();
    }
    return n;
}

void bmh::cheats::use_values(const uint32_t* values, size_t count) {
    for (size_t i = 0; i < session().size(); i++) {
        const std::vector<std::string>& choices = entries()[i].cheat.choices;
        const uint32_t most = choices.empty() ? 1 : (uint32_t)choices.size() - 1;
        session()[i].store(i < count ? std::min(values[i], most) : 0);
    }
    session_in_use.store(true);
}

void bmh::cheats::on_frame(uint8_t* rdram) {
    const bmh::Version version = bmh::running_version();
    if (version == bmh::Version::None) {
        return;
    }
    const std::vector<Entry>& all = entries();
    std::vector<Applied>& state = applied();
    for (size_t i = 0; i < all.size(); i++) {
        const Entry& e = all[i];
        Applied& s = state[i];
        const uint32_t value = value_of(i);
        if (value != s.value && e.restore) {
            restore_bytes(rdram, s);
        }
        s.value = value;
        const std::vector<std::vector<Code>>& codes = version == bmh::Version::JP ? s.jp : version == bmh::Version::EU ? s.eu : s.us;
        if (value == 0 || value > codes.size()) {
            continue;
        }
        run_codes(rdram, s, e.restore, codes[value - 1]);
    }
}

// --- Hooks (bmh.<version>.toml) ----------------------------------------------

// The end of func_80069F0C (USA; Japan func_80069FEC), which sets the level
// to load (gCurrentLevel, s32 at `level`) as a stage is entered: the Test
// Map's 7B, 7C or 7E map in its place.
extern "C" void bmh_cheat_level_chosen(uint8_t* rdram, uint32_t level) {
    static const size_t test_map = [] {
        const std::vector<Entry>& all = entries();
        for (size_t i = 0; i < all.size(); i++) {
            if (all[i].cheat.id == "test_map") {
                return i;
            }
        }
        return all.size();
    }();
    // BMH_DEBUG_LEVEL=<id>: a test enters that level instead (gCurrentLevel,
    // the decomp's MAP_ numbers).
    static const int debug_level = [] {
        const char* v = std::getenv("BMH_DEBUG_LEVEL");
        return v != nullptr && v[0] != '\0' ? std::atoi(v) : -1;
    }();
    if (debug_level >= 0) {
        MEM_W(0, (gpr)(int32_t)level) = debug_level;
        return;
    }
    if (test_map >= entries().size()) {
        return;
    }
    constexpr uint32_t kMaps[] = { 0x7B, 0x7C, 0x7E }; // after Off and Blank
    const uint32_t value = value_of(test_map);
    if (value >= 2 && value - 2 < std::size(kMaps)) {
        MEM_W(0, (gpr)(int32_t)level) = (int32_t)kMaps[value - 2];
    }
}

extern "C" uint32_t bmh_cheat_unlock_bits(uint32_t bits) {
    return bits | (unlocked(Unlock::Gossick) ? 0x2u : 0u);
}

extern "C" uint32_t bmh_cheat_store_unlock_bits(uint8_t* rdram, uint32_t slots, uint32_t slot, uint32_t bits) {
    const uint32_t stored = read8(rdram, slots + (slot & 0xFF) * 0x78);
    const uint32_t cheat_only = bmh_cheat_unlock_bits(0) & ~stored;
    return bits & ~cheat_only;
}

extern "C" uint32_t bmh_cheat_has_bomb(uint32_t has) {
    return unlocked(Unlock::AllBombs) ? 1 : has;
}

// Level Select: while the world map is up (the overlay's main function,
// 80335DE4 in both versions), every stage the save has closed reads as open and
// not cleared, and the map's own checks for moving on to the next planet or
// area pass. The save's bytes are put back as the map closes, before the game
// decides from them what to load, show or save.
namespace {
    // Each stage's progress, a byte (low half 0: closed, 1 to 5: its medal, 6:
    // open): 6 planets of 3 areas of 7 stages.
    constexpr uint32_t kStages = 6 * 3 * 7;
    constexpr uint8_t kStageOpen = 6;
    constexpr uint8_t kNoStage = 127; // in the table of each stage's level

    struct MapAddresses {
        uint32_t progress;
        uint32_t levels; // two bytes a stage
        uint32_t mode;   // 0: the main game (others: the Options screen's)
    };
    constexpr MapAddresses kMapUs = { 0x80134808, 0x80106DA0, 0x80177630 };
    constexpr MapAddresses kMapJp = { 0x801334D8, 0x801066C0, 0x8017761C };
    constexpr MapAddresses kMapEu = { bmh::eu_address(kMapUs.progress), bmh::eu_address(kMapUs.levels), kMapUs.mode };

    // Only the game thread uses these.
    bool map_opened = false;
    bool stage_opened[kStages];

    const MapAddresses& map_addresses() {
        switch (bmh::running_version()) {
            case bmh::Version::JP: return kMapJp;
            case bmh::Version::EU: return kMapEu;
            default: return kMapUs;
        }
    }
}

extern "C" void bmh_cheat_map_start(uint8_t* rdram) {
    const MapAddresses& at = map_addresses();
    // Level Select turned off during a stage it opened: the player comes back to
    // a planet the save hasn't reached, where the map has nowhere to move to and
    // ignores every button. Open the map this once, so they can leave.
    const uint8_t planet = read8(rdram, at.progress - 7);
    const bool stranded = planet >= 1 && planet <= 4 && (read8(rdram, at.progress + planet * 21) & 0xF) == 0;
    map_opened = (unlocked(Unlock::LevelSelect) || stranded) && read8(rdram, at.mode) == 0;
    if (!map_opened) {
        return;
    }
    for (uint32_t i = 0; i < kStages; i++) {
        const uint8_t progress = read8(rdram, at.progress + i);
        stage_opened[i] = (progress & 0xF) == 0 && read8(rdram, at.levels + i * 2) != kNoStage;
        if (stage_opened[i]) {
            MEM_B(0, (gpr)(int32_t)(at.progress + i)) = (int8_t)(progress | kStageOpen);
        }
    }
}

extern "C" void bmh_cheat_map_end(uint8_t* rdram) {
    if (!map_opened) {
        return;
    }
    map_opened = false;
    const uint32_t progress = map_addresses().progress;
    for (uint32_t i = 0; i < kStages; i++) {
        if (stage_opened[i]) {
            MEM_B(0, (gpr)(int32_t)(progress + i)) = (int8_t)(read8(rdram, progress + i) & 0xF0);
        }
    }
}

extern "C" uint32_t bmh_cheat_map_bits(uint32_t bits) {
    return bits | (map_opened ? 0x2u : 0u);
}

extern "C" uint32_t bmh_cheat_map_move(uint32_t open) {
    return map_opened ? 1 : open;
}

extern "C" uint32_t bmh_cheat_gossick_map(uint32_t shown) {
    return unlocked(Unlock::Gossick) || map_opened ? 1 : shown;
}

extern "C" void bmh_cheat_extra_modes(uint8_t* rdram, uint32_t enabled) {
    const Unlock modes[] = { Unlock::SliderRace, Unlock::GoldenBomber, Unlock::TreasureHunt };
    for (int i = 0; i < 3; i++) {
        if (unlocked(modes[i])) {
            MEM_B(1 + i, (gpr)(int32_t)enabled) = 1;
        }
    }
}

// Keep Stats Between Sessions (USA, Europe): the USA version still calls an empty
// load (func_80025978) and save (func_8002598C) for the stats where the
// Japanese version copies them to and from the file in the save buffer
// (Japan func_80025778 and func_80025814): health, max health, bomb, fire
// and gems at 0x4C to 0x50 of the file's 0x78 bytes.
namespace {
    constexpr uint32_t kUsSaveFiles = 0x80057450;
    constexpr uint32_t kUsStats[5] = { // (Europe too)
        0x80165244, // health
        0x80165245, // max health
        0x8016523F, // bomb power
        0x80165240, // fire power
        0x80165241, // gems
    };

    constexpr uint32_t kJpSaveFiles = 0x800572F0;

    uint32_t file_at(int32_t file) {
        const bmh::Version version = bmh::running_version();
        const uint32_t files = version == bmh::Version::JP ? kJpSaveFiles
            : version == bmh::Version::EU ? bmh::eu_address(kUsSaveFiles) : kUsSaveFiles;
        return files + (uint32_t)file * 0x78;
    }

    uint32_t stats_at(int32_t file) {
        return file_at(file) + 0x4C;
    }

    // The most the game's check of a file takes for each (func_80025A1C): past
    // it, the whole file is taken for a damaged one.
    constexpr uint8_t kMostStats[5] = { 8, 8, 3, 3, 199 };

    // Whether anything was past its limit.
    bool limit_stats(uint8_t* rdram, int32_t file) {
        bool changed = false;
        for (int i = 0; i < 5; i++) {
            uint8_t& v = rdram[(stats_at(file) + i - 0x80000000u) ^ 3];
            if (v > kMostStats[i]) {
                v = kMostStats[i];
                changed = true;
            }
        }
        return changed;
    }
}

extern "C" void bmh_cheat_load_stats(uint8_t* rdram, int32_t file) {
    if (file < 0 || file >= 4 || !unlocked(Unlock::KeepStats) || bmh::running_version() == bmh::Version::JP) {
        return;
    }
    uint8_t v[5];
    for (int i = 0; i < 5; i++) {
        v[i] = rdram[(stats_at(file) + i - 0x80000000u) ^ 3];
    }
    // Only values the game could have saved (a file saved with this off has
    // zeros): the game's own limits for these bytes (func_80025A1C).
    const bool sound = v[1] >= 1 && v[1] <= 8 && v[0] >= 1 && v[0] <= v[1] && v[2] < 4 && v[3] < 4 && v[4] < 200;
    if (!sound) {
        return;
    }
    for (int i = 0; i < 5; i++) {
        rdram[(kUsStats[i] - 0x80000000u) ^ 3] = v[i];
    }
    if (bmh::debug_log_enabled()) {
        std::fprintf(stderr, "[BMH CHEATS] file %d's stats loaded: health %u/%u, bomb %u, fire %u, gems %u\n",
            (int)file, v[0], v[1], v[2], v[3], v[4]);
    }
}

extern "C" void bmh_cheat_save_stats(uint8_t* rdram, int32_t file) {
    if (file < 0 || file >= 4 || !unlocked(Unlock::KeepStats) || bmh::running_version() == bmh::Version::JP) {
        return;
    }
    for (int i = 0; i < 5; i++) {
        rdram[(stats_at(file) + i - 0x80000000u) ^ 3] = rdram[(kUsStats[i] - 0x80000000u) ^ 3];
    }
    limit_stats(rdram, file);
}

extern "C" void bmh_cheat_limit_saved_stats(uint8_t* rdram, int32_t file) {
    if (file >= 0 && file < 4) {
        limit_stats(rdram, file);
    }
}

// Files saved with the Max hacks before the limits above were kept: only one
// whose byte sum is right (0x6F of the first 0x6F bytes) is touched.
extern "C" void bmh_cheat_repair_file(uint8_t* rdram, int32_t file) {
    if (file < 0 || file >= 4) {
        return;
    }
    auto at = [&](uint32_t i) -> uint8_t& { return rdram[(file_at(file) + i - 0x80000000u) ^ 3]; };
    auto sum = [&] {
        uint8_t ret = 0;
        for (uint32_t i = 0; i < 0x6F; i++) {
            ret = (uint8_t)(ret + at(i));
        }
        return ret;
    };
    if (sum() == at(0x6F) && limit_stats(rdram, file)) {
        at(0x6F) = sum();
        std::fprintf(stderr, "[BMH] save file %d: bomb, fire or health past the game's limit, put right\n", (int)file + 1);
    }
}
