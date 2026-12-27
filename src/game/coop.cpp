// Co-op: a second Bomberman (COOP_PLAN.md). The game has one player
// (gObjects[0], with its arm/wind object gObjects[1]); player 2 is a second
// set of the player's state kept here, swapped into the player's places in
// RDRAM around a second run of the game's own player update and draw, with
// player 2's controller as the active one. Player 1 keeps the camera.
//
// Player 2 is made by the game's own respawn, run in its place: it gets its
// own model and animation slots and heap allocations, so the swap never
// touches the heap. Its controller is the game's port 2 (src/main/main.cpp),
// read by the game into its per-port arrays like port 1's, so netplay's
// exchanged controller reads carry it too.
//
// Hooks (bmh.*.toml): after the player update in the stage update
// (func_80024744), bmh_coop_player2_update; after the player's two draws in
// the scene draw (func_800821E0), bmh_coop_player2_draw; and where a stage's
// load clears every model slot (func_80019C84), bmh_coop_slots_cleared.
//
// Debugging: BMH_COOP=1 adds player 2 without the Second Player option (a
// larger number has it leave after that many stage updates), and
// BMH_DEBUG_INPUT2 drives it (include/bmh_debug_log.h).
// BMH_DEBUG_PLAYER_WRITES=1 compares RDRAM before and after each player
// update and prints, now and then, the ranges the update changed (outside its
// stack): what the swap has to cover.
#include <algorithm>
#include <array>
#include <cmath>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "recomp.h"
#include "recompui/recompui.h"
#include "ultramodern/config.hpp"

#include "bmh_recomp_hooks.h"
#include "bmh_config.h"
#include "bmh_coop.h"
#include "bmh_debug_log.h"
#include "bmh_hud.h"
#include "bmh_netplay.h"
#include "bmh_player_colors.h"
#include "bmh_second_player.h"
#include "bmh_versions.h"

extern "C" void us_func_80087994(uint8_t* rdram, recomp_context* ctx); // the player's update
extern "C" void us_func_80087C58(uint8_t* rdram, recomp_context* ctx); // the player's draw
extern "C" void us_func_80087D70(uint8_t* rdram, recomp_context* ctx); // its second draw pass
extern "C" void bmh_object_player2(bool drawing); // src/game/interpolation.cpp
extern "C" void us_func_80088694(uint8_t* rdram, recomp_context* ctx); // the player's respawn
extern "C" void us_func_8001A928(uint8_t* rdram, recomp_context* ctx); // frees an object's model slots
extern "C" void us_func_80021BCC(uint8_t* rdram, recomp_context* ctx); // the stage's collisions
extern "C" void us_func_800239E4(uint8_t* rdram, recomp_context* ctx); // the player's damage and pickups
extern "C" void eu_func_800879A4(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_func_80087C68(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_func_80087D80(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_func_800886A4(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_func_8001A928(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_func_80021BCC(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_func_800239E4(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_func_8007E464(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_func_8006E1C4(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_func_80069AE8(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_func_80088A98(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_80087A24(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_80087CE8(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_80087E00(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_80088638(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_8001A728(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_800219CC(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_800237E4(uint8_t* rdram, recomp_context* ctx);
extern "C" void us_func_8007E454(uint8_t* rdram, recomp_context* ctx); // the bombs' update (objects 2 to 5)
extern "C" void jp_func_8007E534(uint8_t* rdram, recomp_context* ctx);
extern "C" void us_func_8006E1B4(uint8_t* rdram, recomp_context* ctx); // an object's shadow
extern "C" void us_func_80069AD8(uint8_t* rdram, recomp_context* ctx); // the stage is cleared (by an exit)
extern "C" void jp_func_80069BB8(uint8_t* rdram, recomp_context* ctx);
extern "C" void us_func_80088A88(uint8_t* rdram, recomp_context* ctx); // the player's form changes (USA, for a test)
extern "C" void jp_func_8006E294(uint8_t* rdram, recomp_context* ctx);

namespace {
    constexpr size_t kRdram = 0x400000;

    bool probe_enabled() {
        static const bool enabled = [] {
            const char* v = std::getenv("BMH_DEBUG_PLAYER_WRITES");
            return v != nullptr && v[0] != '\0' && v[0] != '0';
        }();
        return enabled;
    }

    std::vector<uint8_t> before;
    std::vector<uint32_t> changed_count;
    uint64_t updates = 0;

    void print_ranges() {
        std::printf("[BMH COOP] after %llu player updates, changed RDRAM (address: bytes, updates):\n", (unsigned long long)updates);
        size_t i = 0;
        while (i < kRdram) {
            if (changed_count[i] == 0) {
                i++;
                continue;
            }
            size_t end = i;
            uint32_t most = 0;
            // Merge ranges less than 16 bytes apart.
            for (size_t j = i; j < kRdram && j < end + 16; j++) {
                if (changed_count[j] != 0) {
                    end = j;
                    if (changed_count[j] > most) {
                        most = changed_count[j];
                    }
                }
            }
            std::printf("  0x%08zX: 0x%zX, %u\n", 0x80000000 + i, end - i + 1, most);
            i = end + 1;
        }
        std::fflush(stdout);
    }
}

namespace {
    using GameFunc = void (*)(uint8_t*, recomp_context*);
    struct Range { uint32_t addr, size; };

    // One version's places (USA from the decomp's names; Japanese by the code
    // that uses them).
    struct Places {
        GameFunc update, draw, draw2, respawn, free_object, collide, damage, bombs, shadow, clear;
        // The player's own state. Not the heap: each player's model and
        // animation instances are its own allocations.
        Range state[57];
        uint32_t bomb_power, health, max_health, lives;
        uint32_t active_button, active_pressed, active_stick_x, active_stick_y, active_dir, active_dir_pressed;
        uint32_t camera_type, view_rot_y, game_paused;
        uint32_t exit_reason; // s8, then a second s8: why the stage ends (1: the player died)
        uint32_t hud_shown;   // s8
        // What the respawn resets that's the stage's: the keys (s8), and the
        // three story items (s8 each). At most 3 bytes each.
        Range stage_kept[2];
        uint32_t form;        // s8: the player's form, which vehicle (0: on foot)
        uint32_t held_bomb;   // s16: the object of the bomb being held (0: none), in state
        // u8: counted by each drawing, hidden at every other one: the health bar's last block on hot
        // floors, the player after a hit. In state.
        uint32_t blinks[2];
    };

    const Places us_places = {
        us_func_80087994, us_func_80087C58, us_func_80087D70, us_func_80088694, us_func_8001A928,
        us_func_80021BCC, us_func_800239E4, us_func_8007E454, us_func_8006E1B4, us_func_80069AD8,
        {
            { 0x80154150, 2 * 0x150 }, // gObjects[0..1]
            { 0x8016523F, 2 },         // bomb and fire power
            { 0x80165244, 1 },         // health
            { 0x801651A0, 0x40 },      // ground and physics (func_80087E14)
            { 0x80177550, 0x40 },      // the player's matrix
            { 0x8016E080, 1 },         // what the player stands in (damage, func_800239E4)
            { 0x8016E088, 1 },         // the damage taken this frame (func_800239E4)
            { 0x80177648, 4 },         // the same, as the player update reads it
            { 0x8016E0D0, 1 },         // hurt while busy (blinks)
            { 0x8016E110, 1 },         // hot-floor state and timer (func_800841E8)
            { 0x8016E112, 2 },
            { 0x8016E115, 1 },         // health blink counter (HUD)
            { 0x8016E250, 1 },         // hurt blink counter (func_80087C58)
            { 0x80165250, 1 },         // the bomb type: normal, salt, ice, remote (pickups, func_80022B54)
            { 0x80165258, 1 },         // the suit
            { 0x80165260, 1 },         // the see-through item
            { 0x80165268, 1 },         // the glove
            // The rest of what only the player's own code keeps, and its respawn resets: the bomb it holds,
            // kicks, ledges, slopes, water, how long it has stood idle.
            { 0x8016E090, 1 }, { 0x8016E094, 1 }, { 0x8016E09C, 2 }, { 0x8016E0A4, 2 },
            { 0x8016E0AC, 2 }, { 0x8016E0B4, 2 }, { 0x8016E0F8, 1 }, { 0x8016E100, 2 },
            { 0x8016E108, 2 }, { 0x8016E118, 4 }, { 0x8016E21C, 2 }, { 0x8016E228, 1 },
            { 0x8016E238, 4 }, { 0x8016E248, 1 }, { 0x8016E258, 4 }, { 0x8016E260, 4 },
            { 0x8016E268, 1 }, { 0x8016E270, 4 }, { 0x8016E278, 4 }, { 0x8016E27D, 1 },
            { 0x8016E288, 1 }, { 0x8016E298, 2 }, { 0x8016E2A8, 2 }, { 0x8016E2B8, 2 },
            { 0x8016E2C0, 1 }, { 0x8016E2C8, 1 }, { 0x8016E2D8, 1 }, { 0x8016E2E8, 2 },
            { 0x8016E2F8, 2 }, { 0x8016E308, 4 }, { 0x8016E318, 2 }, { 0x8016E338, 1 },
            { 0x8016E340, 4 }, { 0x8016E348, 4 }, { 0x80165270, 2 }, { 0x80165278, 2 },
            { 0x80165280, 2 }, { 0x80165288, 4 }, { 0x8016C290, 4 }, { 0x8016CA98, 4 },
        },
        0x8016523F, 0x80165244, 0x80165245, 0x80165243,
        0x8016E37E, 0x8016E384, 0x8016E38C, 0x8016E394, 0x8016E39C, 0x8016E3A0,
        0x801765EC, 0x8016E15C, 0x801765F4,
        0x8016E3CC, 0x801779F8,
        { { 0x80165242, 1 }, { 0x80165246, 3 } },
        0x8016523E,
        0x8016E100,
        { 0x8016E115, 0x8016E250 },
    };
    const Places jp_places = {
        jp_func_80087A24, jp_func_80087CE8, jp_func_80087E00, jp_func_80088638, jp_func_8001A728,
        jp_func_800219CC, jp_func_800237E4, jp_func_8007E534, jp_func_8006E294, jp_func_80069BB8,
        {
            { 0x80154150, 2 * 0x150 },
            { 0x80165239, 2 },
            { 0x8016523E, 1 },
            { 0x801651A0, 0x40 },
            { 0x80177540, 0x40 },
            { 0x80165270, 1 },
            { 0x80165278, 1 },
            { 0x80177634, 4 },
            { 0x8016E090, 1 },
            { 0x8016E0AC, 1 },
            { 0x8016E0B4, 2 },
            { 0x8016E0D0, 1 },
            { 0x8016E1B4, 1 },
            { 0x80165243, 4 },         // bomb type, suit, see-through, glove: one byte each here
            // As in the USA version's.
            { 0x80165280, 1 }, { 0x80165288, 1 }, { 0x8016C290, 2 }, { 0x8016CA98, 2 },
            { 0x8016E080, 2 }, { 0x8016E088, 2 }, { 0x8016E094, 1 }, { 0x8016E09C, 2 },
            { 0x8016E0A4, 2 }, { 0x8016E0F8, 4 }, { 0x8016E126, 2 }, { 0x8016E129, 1 },
            { 0x8016E12C, 4 }, { 0x8016E139, 1 }, { 0x8016E21C, 4 }, { 0x8016E228, 4 },
            { 0x8016E238, 1 }, { 0x8016E240, 4 }, { 0x8016E248, 4 }, { 0x8016E250, 1 },
            { 0x8016E258, 1 }, { 0x8016E260, 2 }, { 0x8016E268, 2 }, { 0x8016E270, 2 },
            { 0x8016E278, 1 }, { 0x8016E27A, 1 }, { 0x8016E288, 1 }, { 0x8016E298, 2 },
            { 0x8016E2A8, 2 }, { 0x8016E2B8, 4 }, { 0x8016E2C0, 2 }, { 0x8016E2D8, 1 },
            { 0x8016E2E8, 4 }, { 0x8016E2F8, 4 }, { 0x80165248, 2 }, { 0x8016524A, 2 },
            { 0x80165250, 2 }, { 0x80165258, 4 }, { 0x80165260, 4 }, { 0x80165268, 4 },
        },
        0x80165239, 0x8016523E, 0x8016523F, 0x8016523D,
        0x8016E37E, 0x8016E382, 0x8016E388, 0x8016E390, 0x8016E398, 0x8016E3A0,
        0x801765E4, 0x8016E15C, 0x801765EC,
        0x8016E3D0, 0x801779F0,
        { { 0x8016523C, 1 }, { 0x80165240, 3 } },
        0x80165238,
        0x8016E09C,
        { 0x8016E0D0, 0x8016E1B4 },
    };

    // Europe: the USA version's variables (all at the same addresses here), and its functions.
    const Places eu_places = [] {
        Places p = us_places;
        p.update = eu_func_800879A4;
        p.draw = eu_func_80087C68;
        p.draw2 = eu_func_80087D80;
        p.respawn = eu_func_800886A4;
        p.free_object = eu_func_8001A928;
        p.collide = eu_func_80021BCC;
        p.damage = eu_func_800239E4;
        p.bombs = eu_func_8007E464;
        p.shadow = eu_func_8006E1C4;
        p.clear = eu_func_80069AE8;
        return p;
    }();

    // The game's per-port controller arrays (UpdateControllers), the same in both.
    constexpr uint32_t cont_curr_button = 0x8016E290;   // u16[4]
    constexpr uint32_t cont_button_pressed = 0x8016E2B0;
    constexpr uint32_t cont_stick_x = 0x8016E2BC;       // s8[4]
    constexpr uint32_t cont_stick_y = 0x8016E2C4;
    constexpr uint32_t cont_curr_dir = 0x8016E2D0;      // u16[4]
    constexpr uint32_t cont_dir_pressed = 0x8016E2F0;
    constexpr uint32_t player_object = 0x80154150;     // gObjects[0]; Pos first
    constexpr uint32_t object_size = 0x150;
    constexpr uint32_t object_interacting = 0x104;     // s16: the object touching it this frame, or -1
    constexpr uint32_t object_action = 0xA4;           // s16: 0 for a free object
    constexpr uint32_t first_bomb = 2, bomb_count = 4; // gObjects[2..5] (Get_InactiveObject)
    constexpr uint32_t first_blast = 6, blast_count = 8; // gObjects[6..13]: what hurts the player (func_80021BCC)

    const Places* places() {
        switch (bmh::running_version()) {
            case bmh::Version::US: return &us_places;
            case bmh::Version::JP: return &jp_places;
            case bmh::Version::EU: return &eu_places;
            default: return nullptr;
        }
    }

    // BMH_COOP: 1 adds player 2 without the Second Player option; a larger
    // number also has it leave after that many of the stage's updates.
    int forced() {
        static const int value = [] {
            const char* v = std::getenv("BMH_COOP");
            return v != nullptr ? std::atoi(v) : 0;
        }();
        return value;
    }

    bool wanted(int stage_updates) {
        if (forced() > 0) {
            return forced() == 1 || stage_updates < forced();
        }
        return bmh::second_player::joined();
    }

    // RDRAM keeps 32-bit words in host order: a byte or halfword is at its
    // address with the low bits flipped.
    uint8_t& byte_at(uint8_t* rdram, uint32_t addr) { return rdram[(addr - 0x80000000u) ^ 3]; }
    uint16_t read16(uint8_t* rdram, uint32_t addr) { return *(uint16_t*)&rdram[(addr - 0x80000000u) ^ 2]; }
    void write16(uint8_t* rdram, uint32_t addr, uint16_t v) { *(uint16_t*)&rdram[(addr - 0x80000000u) ^ 2] = v; }
    uint32_t read32(uint8_t* rdram, uint32_t addr) { return *(uint32_t*)&rdram[addr - 0x80000000u]; }
    void write32(uint8_t* rdram, uint32_t addr, uint32_t v) { *(uint32_t*)&rdram[addr - 0x80000000u] = v; }
    float readf(uint8_t* rdram, uint32_t addr) { uint32_t v = read32(rdram, addr); float f; std::memcpy(&f, &v, 4); return f; }
    void writef(uint8_t* rdram, uint32_t addr, float f) { uint32_t v; std::memcpy(&v, &f, 4); write32(rdram, addr, v); }

    // One player's state, out of RDRAM.
    struct Snapshot {
        std::vector<uint8_t> bytes;
        void save(uint8_t* rdram, const Places& at) {
            bytes.clear();
            for (const Range& r : at.state) {
                for (uint32_t i = 0; i < r.size; i++) {
                    bytes.push_back(byte_at(rdram, r.addr + i));
                }
            }
        }
        void load(uint8_t* rdram, const Places& at) const {
            size_t n = 0;
            for (const Range& r : at.state) {
                for (uint32_t i = 0; i < r.size; i++) {
                    byte_at(rdram, r.addr + i) = bytes[n++];
                }
            }
        }
        // A byte of the state, by its address in RDRAM.
        uint8_t* at_addr(const Places& at, uint32_t addr) {
            size_t n = 0;
            for (const Range& r : at.state) {
                if (addr >= r.addr && addr < r.addr + r.size) {
                    return n + (addr - r.addr) < bytes.size() ? &bytes[n + (addr - r.addr)] : nullptr;
                }
                n += r.size;
            }
            return nullptr;
        }
    };

    // The active controller (UpdateActiveController's globals).
    struct ActiveController { uint16_t button, pressed, dir, dir_pressed; float x, y; };

    ActiveController save_active(uint8_t* rdram, const Places& at) {
        return { read16(rdram, at.active_button), read16(rdram, at.active_pressed), read16(rdram, at.active_dir),
            read16(rdram, at.active_dir_pressed), readf(rdram, at.active_stick_x), readf(rdram, at.active_stick_y) };
    }
    void load_active(uint8_t* rdram, const Places& at, const ActiveController& a) {
        write16(rdram, at.active_button, a.button);
        write16(rdram, at.active_pressed, a.pressed);
        write16(rdram, at.active_dir, a.dir);
        write16(rdram, at.active_dir_pressed, a.dir_pressed);
        writef(rdram, at.active_stick_x, a.x);
        writef(rdram, at.active_stick_y, a.y);
    }

    // The same on every device: a PC and a phone in netplay must turn the stick alike, and the C
    // libraries' sin and cos can differ in the last bit. Only +, -, * and floor.
    void portable_sincos(float angle, float& s_out, float& c_out) {
        constexpr double half_pi = 1.5707963267948966;
        const double q = std::floor(angle / half_pi + 0.5);
        const double r = angle - q * half_pi, z = r * r;
        const double s = r * (1 + z * (-1 / 6.0 + z * (1 / 120.0 + z * (-1 / 5040.0 + z * (1 / 362880.0 - z / 39916800.0)))));
        const double c = 1 + z * (-0.5 + z * (1 / 24.0 + z * (-1 / 720.0 + z * (1 / 40320.0 - z / 3628800.0))));
        const int quarter = (int)((int64_t)q & 3);
        s_out = (float)(quarter == 0 ? s : quarter == 1 ? c : quarter == 2 ? -s : -c);
        c_out = (float)(quarter == 0 ? c : quarter == 1 ? -s : quarter == 2 ? -c : s);
    }

    // Port 2 as the active controller, as the stage update makes port 1
    // (func_80024744): UpdateActiveController(1), then for the cameras that
    // turn, the stick turned by the camera's angle (guRotateF about y, then
    // guMtxXFMF).
    ActiveController port2(uint8_t* rdram, const Places& at) {
        const uint32_t port = 1;
        ActiveController a{
            read16(rdram, cont_curr_button + port * 2), read16(rdram, cont_button_pressed + port * 2),
            read16(rdram, cont_curr_dir + port * 2), read16(rdram, cont_dir_pressed + port * 2),
            (float)(int8_t)byte_at(rdram, cont_stick_x + port), (float)(int8_t)byte_at(rdram, cont_stick_y + port),
        };
        const int32_t camera = (int32_t)read32(rdram, at.camera_type);
        if (camera == 1 || camera == 2 || (camera >= 5 && camera <= 8)) {
            const float angle = readf(rdram, at.view_rot_y) * 3.14159265f / 180.0f;
            float s, c;
            portable_sincos(angle, s, c);
            const float x = a.x, y = a.y;
            a.x = c * x + s * y;
            a.y = -s * x + c * y;
        }
        return a;
    }

    // The camera, the same in every version: x to z each.
    constexpr uint32_t view_at = 0x8016E140, view_eye = 0x8016E14C, view_up = 0x8016E164;

    // The 3D view's width over its height. In netplay 4:3, which every window shows.
    double view_ratio() {
        constexpr double original = 4.0 / 3.0;
        if (bmh::netplay::active() ||
            ultramodern::renderer::get_graphics_config().ar_option == ultramodern::renderer::AspectRatio::Original) {
            return original;
        }
        int width = 0, height = 0;
        recompui::get_window_size(width, height);
        return width > 0 && height > 0 ? std::max(original, (double)width / height) : original;
    }

    bool shared_health() {
        return bmh::config::get_coop_shared_health();
    }

    // Swaps player 2 in for a call and back out. With Shared health both
    // players' health is one value: player 2 gets player 1's, and player 1
    // gets back whatever it became.
    template <typename F>
    void as_player2(uint8_t* rdram, const Places& at, Snapshot& p2, F&& run) {
        Snapshot p1;
        p1.save(rdram, at);
        const bool shared = shared_health();
        if (shared) {
            if (uint8_t* h = p2.at_addr(at, at.health)) {
                *h = byte_at(rdram, at.health);
            }
        }
        p2.load(rdram, at);
        run();
        p2.save(rdram, at);
        if (shared) {
            uint8_t* h1 = p1.at_addr(at, at.health);
            uint8_t* h2 = p2.at_addr(at, at.health);
            if (h1 != nullptr && h2 != nullptr) {
                *h1 = *h2;
            }
        }
        p1.load(rdram, at);
    }

    // Player 2 joins once the stage has run this many updates.
    constexpr int kJoinDelay = 30;
    // After player 2 dies (Separate health), how long until it comes back.
    constexpr int kBackDelay = 60;

    enum class Status {
        Out,     // not in this stage (yet)
        Live,
        Down,    // died; back beside player 1 after kBackDelay, for a life
        NoLives, // died with no lives left: back in the next stage
    };

    struct Player2 {
        Status status = Status::Out;
        int updates = 0; // in this stage
        int down_updates = 0;
        uint8_t form = 0; // the player's form (vehicle) it joined in
        // Where it came in, to be beside, and which of the places there it's at (find_room).
        float beside[3] = {}, beside_by = 0;
        int place = 0, place_updates = 0;
        bool landed = false;
        // Keep Player 2 in View: where it was at the last update, and the height of the ground it was last on.
        double last[3] = {};
        double speed[2] = {}; // x and z
        double ground = 0;
        // And player 1's, and the camera's: how much of player 1's walking it follows.
        double p1_last[3] = {}, p1_speed[2] = {}, last_eye[3] = {};
        double follows[2] = { 1, 1 };
        Snapshot state;
        bool bombs[bomb_count] = {}; // the bombs player 2 made
        bool blasts[blast_count] = {}; // and their blasts
    } p2;

    // A height that stays the same for a few updates is the ground's: at the top of a jump it's only for one or two.
    struct Standing {
        float height = 0;
        int updates = 0;
        bool known = false; // stood somewhere since the stage's start
        float ground = 0;   // the last height it was
        // True while standing.
        bool update(float now) {
            updates = now == height ? updates + 1 : 0;
            height = now;
            if (updates < 3) {
                return false;
            }
            ground = now;
            known = true;
            return true;
        }
    };
    Standing p1_standing, p2_standing;

    uint32_t object_action_at(uint32_t obj) {
        return player_object + obj * object_size + object_action;
    }

    // The blasts free now, and those taken while player 2's code ran.
    struct BlastsBefore {
        bool free[blast_count];
        explicit BlastsBefore(uint8_t* rdram) {
            for (uint32_t i = 0; i < blast_count; i++) {
                if (read16(rdram, object_action_at(first_blast + i)) == 0) {
                    p2.blasts[i] = false;
                }
                free[i] = read16(rdram, object_action_at(first_blast + i)) == 0;
            }
        }
        void mark_player2s(uint8_t* rdram) const {
            for (uint32_t i = 0; i < blast_count; i++) {
                if (free[i] && read16(rdram, object_action_at(first_blast + i)) != 0) {
                    p2.blasts[i] = true;
                }
            }
        }
    };

    // Without friendly fire: a player touched by the other's blast this
    // update is not (the collision pass, func_80021BCC, has just run).
    void undo_other_blasts(uint8_t* rdram, bool player2) {
        if (bmh::config::get_coop_friendly_fire()) {
            return;
        }
        for (uint32_t obj = 0; obj < 2; obj++) {
            const uint32_t touching = player_object + obj * object_size + object_interacting;
            const int16_t other = (int16_t)read16(rdram, touching);
            if (other < (int)first_blast || other >= (int)(first_blast + blast_count)) {
                continue;
            }
            if (p2.blasts[other - first_blast] != player2) {
                write16(rdram, touching, 0xFFFF);
                const uint32_t blast_touching = player_object + other * object_size + object_interacting;
                if ((int16_t)read16(rdram, blast_touching) == (int16_t)obj) {
                    write16(rdram, blast_touching, 0xFFFF);
                }
            }
        }
    }

    // A bomb object's action, 0 when the object is free.
    uint32_t bomb_action(uint32_t i) {
        return player_object + (first_bomb + i) * object_size + object_action;
    }

    // Bombs that went off are nobody's.
    void forget_free_bombs(uint8_t* rdram) {
        for (uint32_t i = 0; i < bomb_count; i++) {
            if (read16(rdram, bomb_action(i)) == 0) {
                p2.bombs[i] = false;
            }
        }
    }

    // BMH_DEBUG_COOP_POS: log where the players are and what player 2 touches.
    bool debug_positions() {
        static const bool on = bmh::debug_log_enabled() && std::getenv("BMH_DEBUG_COOP_POS") != nullptr;
        return on;
    }

    // Every 30 updates, or BMH_DEBUG_COOP_POS's number if it's more than 1 (or 0: every one).
    int debug_position_every() {
        static const int every = [] {
            const int v = std::atoi(std::getenv("BMH_DEBUG_COOP_POS"));
            return v == 1 ? 30 : std::max(v, 1);
        }();
        return every;
    }

    bool normalize(double (&v)[3]) {
        const double l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (!(l > 1e-6) || !std::isfinite(l)) {
            return false;
        }
        for (double& c : v) {
            c /= l;
        }
        return true;
    }

    // Keep Player 2 in View. Only sticks are held back, never a position, which the game's ground
    // and walls have set. The same on every device in netplay, as in portable_sincos: +, -, *, /
    // and sqrt.
    //
    // The picture's four edges (left, right, bottom, top), as planes through the camera's eye,
    // and how far inside each one player 2 is.
    struct PictureEdges {
        double normal[4][3];
        double inside[4];
        double across[3]; // level, to the picture's right

        bool set(uint8_t* rdram, const double (&feet)[3]) {
            constexpr double tan_half_height = 0.46630765815499859; // of 50 degrees, the game's view
            constexpr double side = 70;              // room for the body at the sides
            constexpr double bottom = 20, top = -40; // for the feet at the bottom and the top
            double eye[3], front[3], up[3], right[3];
            for (uint32_t i = 0; i < 3; i++) {
                eye[i] = readf(rdram, view_eye + i * 4);
                front[i] = readf(rdram, view_at + i * 4) - eye[i];
                up[i] = readf(rdram, view_up + i * 4);
            }
            auto cross = [](const double (&p)[3], const double (&q)[3], double (&out)[3]) {
                out[0] = p[1] * q[2] - p[2] * q[1];
                out[1] = p[2] * q[0] - p[0] * q[2];
                out[2] = p[0] * q[1] - p[1] * q[0];
            };
            if (!normalize(front)) {
                return false;
            }
            cross(front, up, right);
            if (!normalize(right)) {
                return false;
            }
            cross(right, front, up);
            const double wide = tan_half_height * view_ratio(), high = tan_half_height;
            for (int i = 0; i < 3; i++) {
                normal[0][i] = front[i] * wide + right[i];
                normal[1][i] = front[i] * wide - right[i];
                normal[2][i] = front[i] * high + up[i];
                normal[3][i] = front[i] * high - up[i];
            }
            const double room[4] = { side, side, bottom, top };
            for (int e = 0; e < 4; e++) {
                normalize(normal[e]);
                inside[e] = -room[e];
                for (int i = 0; i < 3; i++) {
                    inside[e] += normal[e][i] * (feet[i] - eye[i]);
                }
            }
            across[0] = right[0];
            across[1] = 0;
            across[2] = right[2];
            return normalize(across);
        }

        // Too far out for a stick to have done it: the camera turned, or a player fell or was
        // moved. Then nobody is held back, so nobody gets stuck.
        bool left_behind(double by) const {
            return !(inside[0] > -by && inside[1] > -by && inside[2] > -by && inside[3] > -by);
        }
    };

    // How far a player at this speed goes once they let go of the stick, after one more update.
    // The game's braking: this much slower each update.
    constexpr double brake = 1.5;
    void coast(const double (&speed)[2], double (&to)[2]) {
        const double updates = 1 + std::sqrt(speed[0] * speed[0] + speed[1] * speed[1]) / (2 * brake);
        to[0] = speed[0] * updates;
        to[1] = speed[1] * updates;
    }

    // Takes the part of a player's stick that would have player 2 stop outside the picture.
    // `moves`: how player 2 moves in the picture as this player moves by one, in x and z.
    // `anyway`: how much player 2 still moves in it whatever this player does.
    void hold_stick(const PictureEdges& edges, ActiveController& a, const double (&speed)[2],
        const double (&moves)[2], const double (&anyway)[2]) {
        const double length = std::sqrt((double)a.x * a.x + (double)a.y * a.y);
        if (!(length > 0)) {
            return;
        }
        // The stick walks right to +x and up to -z.
        double x = a.x / length, z = -a.y / length;
        auto stays = [&](double push_x, double push_z) {
            const double pushed[2] = { speed[0] + push_x * brake, speed[1] + push_z * brake };
            double to[2];
            coast(pushed, to);
            for (int e = 0; e < 4; e++) {
                const double nx = edges.normal[e][0], nz = edges.normal[e][2];
                const double out = nx * to[0] * moves[0] + nz * to[1] * moves[1];
                if (out < -1e-6 && edges.inside[e] + out + nx * anyway[0] + nz * anyway[1] < 0) {
                    return false;
                }
            }
            return true;
        };
        if (stays(x, z)) {
            return;
        }
        // Over an edge: what's left of it across the picture or into it, if that stays inside, so
        // they slide along the edge only when pushed that way too.
        const double (&across)[3] = edges.across;
        const double by_x = x * across[0] + z * across[2], by_z = x * across[2] - z * across[0];
        const double across_x = across[0] * by_x, across_z = across[2] * by_x;
        const double into_x = across[2] * by_z, into_z = -across[0] * by_z;
        const bool across_ok = by_x * by_x > 0.04 && stays(across_x, across_z);
        const bool into_ok = by_z * by_z > 0.04 && stays(into_x, into_z);
        x = across_ok ? across_x : into_ok ? into_x : 0;
        z = across_ok ? across_z : into_ok ? into_z : 0;
        a.x = (float)(x * length);
        a.y = (float)(-z * length);
    }

    // A player's level speed, from where they were an update ago; none after a warp.
    bool speed_from(const double (&now)[3], double (&last)[3], double (&speed)[2]) {
        speed[0] = now[0] - last[0];
        speed[1] = now[2] - last[2];
        const bool warped = std::fabs(speed[0]) > 60 || std::fabs(speed[1]) > 60 || std::fabs(now[1] - last[1]) > 100;
        if (warped) {
            speed[0] = speed[1] = 0;
        }
        for (int i = 0; i < 3; i++) {
            last[i] = now[i];
        }
        return warped;
    }

    void position(uint8_t* rdram, uint32_t addr, double (&out)[3]) {
        for (uint32_t i = 0; i < 3; i++) {
            out[i] = readf(rdram, addr + i * 4);
        }
    }

    // Both Stop: this far out, player 1 is let go on. Player 2 Stops: player 2 can walk back freely.
    constexpr double both_behind = 200, player2_behind = 100;

    // Player 2's stick, with player 2 in the player's place.
    void keep_player2_in_view(uint8_t* rdram, ActiveController& a) {
        double feet[3];
        position(rdram, player_object, feet);
        // In a jump the ground they left counts, or jumping would carry them over the bottom.
        const double last_height = p2.last[1];
        const bool warped = speed_from(feet, p2.last, p2.speed);
        if (warped || feet[1] == last_height || feet[1] < p2.ground) {
            p2.ground = feet[1];
        }
        const bmh::config::KeepInView keep = bmh::config::get_coop_keep_in_view();
        if (keep == bmh::config::KeepInView::Off || p2.form != 0) {
            return;
        }
        const bool both = keep == bmh::config::KeepInView::Both;
        feet[1] = p2.ground;
        PictureEdges edges;
        if (!edges.set(rdram, feet)) {
            return;
        }
        if (debug_positions() && p2.updates % debug_position_every() == 0) {
            std::fprintf(stderr, "[BMH COOP] view: inside left %.0f right %.0f bottom %.0f top %.0f, camera follows %.2f %.2f\n",
                edges.inside[0], edges.inside[1], edges.inside[2], edges.inside[3], p2.follows[0], p2.follows[1]);
        }
        if (edges.left_behind(both ? both_behind : player2_behind)) {
            return;
        }
        double anyway[2] = {};
        if (both) {
            coast(p2.p1_speed, anyway);
            anyway[0] *= -p2.follows[0];
            anyway[1] *= -p2.follows[1];
        }
        hold_stick(edges, a, p2.speed, { 1, 1 }, anyway);
    }

    // Both Stop: player 1's, before their update. The camera goes along with player 1, mostly one
    // to one an update later, but less or not at all where a stage stops it: `follows` is how much
    // it did when they last walked.
    void keep_player2_with_player1(uint8_t* rdram, const Places& at) {
        double feet[3], eye[3], eye_speed[2];
        position(rdram, player_object, feet);
        position(rdram, view_eye, eye);
        const double before[2] = { p2.p1_speed[0], p2.p1_speed[1] };
        const bool cut = speed_from(eye, p2.last_eye, eye_speed);
        const bool warped = speed_from(feet, p2.p1_last, p2.p1_speed);
        for (int i = 0; i < 2; i++) {
            if (cut || warped) {
                p2.follows[i] = 1;
            } else if (std::fabs(before[i]) > 6) {
                p2.follows[i] = std::min(std::max(eye_speed[i] / before[i], 0.0), 1.25);
            }
        }
        if (bmh::config::get_coop_keep_in_view() != bmh::config::KeepInView::Both || p2.status != Status::Live ||
            p2.form != 0 || byte_at(rdram, at.form) != 0) {
            return;
        }
        double other[3] = { p2.last[0], p2.ground, p2.last[2] };
        PictureEdges edges;
        if (!edges.set(rdram, other) || edges.left_behind(both_behind)) {
            return;
        }
        ActiveController a = save_active(rdram, at);
        double anyway[2];
        coast(p2.speed, anyway);
        // Some cameras look ahead of player 1, going faster than them, and on after they stop, until
        // they're this far ahead: that's still to come.
        constexpr double look_ahead = 250;
        if (p2.follows[0] > 1.1 && p2.p1_speed[0] != 0) { // sideways only
            const double ahead = eye[0] - feet[0];
            anyway[0] -= p2.p1_speed[0] > 0 ? std::max(look_ahead - ahead, 0.0) : std::min(-look_ahead - ahead, 0.0);
        }
        hold_stick(edges, a, p2.p1_speed, { -p2.follows[0], -p2.follows[1] }, anyway);
        load_active(rdram, at, a);
    }

    bool live() {
        return p2.status == Status::Live;
    }

    void log(const char* what) {
        if (bmh::debug_log_enabled()) {
            std::fprintf(stderr, "[BMH COOP] player 2 %s\n", what);
        }
    }

    // The places beside where player 2 comes in: right, left, in front, behind, and the very place.
    constexpr float kPlaces[5][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 0, 0 } };

    // With player 2 in the player's place.
    void put_beside(uint8_t* rdram) {
        writef(rdram, player_object, p2.beside[0] + kPlaces[p2.place][0] * p2.beside_by);
        writef(rdram, player_object + 4, p2.beside[1]);
        writef(rdram, player_object + 8, p2.beside[2] + kPlaces[p2.place][1] * p2.beside_by);
    }

    // After player 2's update, with it in the player's place, until it has landed where it came in:
    // inside a wall the game has put it on top of that, and past a ledge it falls. Then the next place.
    // Some stages start in the air, so a ledge is told by the ground player 1 stood on, not by how far it fell.
    void find_room(uint8_t* rdram) {
        if (p2.landed || p2.form != 0) {
            return;
        }
        const float y = readf(rdram, player_object + 4);
        const bool standing = p2_standing.update(y);
        const bool on_wall = y - p2.beside[1] > 250.0f; // a jump goes up 250
        const bool past_ledge = p1_standing.known && y < p1_standing.ground - 150.0f;
        if ((on_wall || past_ledge) && p2.place + 1 < 5) {
            p2.place++;
            p2.place_updates = 0;
            p2_standing = {};
            if (p1_standing.known) { // no second fall from the sky
                p2.beside[1] = std::min(p2.beside[1], p1_standing.ground + 40.0f);
            }
            put_beside(rdram);
        } else if (standing || ++p2.place_updates > 120) {
            p2.landed = true;
        }
    }

    // Player 2 joins: the game's respawn, run in its place, gives it its own
    // model slots at the stage's start; it goes a little to the side of that,
    // or of player 1 when coming back after dying. Full health.
    void join(uint8_t* rdram, recomp_context* ctx, const Places& at, bool beside_player1) {
        Snapshot p1;
        p1.save(rdram, at);
        const float p1x = readf(rdram, player_object), p1y = readf(rdram, player_object + 4), p1z = readf(rdram, player_object + 8);
        // Player 2 starts from player 1's state, minus player 1's model and
        // animation slots, or the respawn would free them.
        for (uint32_t obj = 0; obj < 2; obj++) {
            for (uint32_t i = 0; i < 8; i++) {
                write16(rdram, player_object + obj * object_size + 0x140 + i * 2, 0xFFFF);
            }
        }
        // The respawn also resets what's the stage's, not the player's: the
        // keys and items found so far (func_80087E14). Those are put back
        // after it. (The special bombs and the rest of the player's own are
        // in the state, which player 1 gets back below.)
        uint8_t kept[2][3];
        for (int i = 0; i < 2; i++) {
            for (uint32_t j = 0; j < at.stage_kept[i].size; j++) {
                kept[i][j] = byte_at(rdram, at.stage_kept[i].addr + j);
            }
        }
        at.respawn(rdram, ctx);
        if (beside_player1) {
            p2.beside[0] = p1x;
            p2.beside[1] = p1y + 40.0f;
            p2.beside[2] = p1z;
            p2.beside_by = 60.0f;
        } else {
            for (uint32_t i = 0; i < 3; i++) {
                p2.beside[i] = readf(rdram, player_object + i * 4);
            }
            p2.beside_by = 100.0f;
        }
        p2.place = p2.place_updates = 0;
        p2.landed = false;
        p2_standing = {};
        put_beside(rdram);
        byte_at(rdram, at.health) = byte_at(rdram, at.max_health);
        p2.state.save(rdram, at);
        for (int i = 0; i < 2; i++) {
            for (uint32_t j = 0; j < at.stage_kept[i].size; j++) {
                byte_at(rdram, at.stage_kept[i].addr + j) = kept[i][j];
            }
        }
        p1.load(rdram, at);
        p2.status = Status::Live;
        p2.form = byte_at(rdram, at.form);
        log(beside_player1 ? "is back" : "joins");
        if (bmh::debug_log_enabled() && &at != &jp_places) {
            std::fprintf(stderr, "[BMH COOP] after the join: player 1's bomb type %d, keys %d; player 2's bomb type %d; level %d, form %d\n",
                byte_at(rdram, 0x80165250), byte_at(rdram, 0x80165242), *p2.state.at_addr(at, 0x80165250),
                (int)read32(rdram, 0x8016E428), byte_at(rdram, 0x8016523E));
        }
    }

    // Every object's contact fields (gObjects[2..77]: who it touches, how,
    // the angles between), set aside so player 2's collision pass starts as
    // player 1's did, with no object touching another.
    constexpr uint32_t kContactAt = 0x104, kContactSize = 0x2C; // interactingObjIdx to the angles (0x12C)
    constexpr uint32_t kObjects = 78;
    struct SetAsideContacts {
        uint8_t saved[kObjects][kContactSize];
        explicit SetAsideContacts(uint8_t* rdram) {
            for (uint32_t i = 2; i < kObjects; i++) {
                // Whole words: the bytes stay as RDRAM has them.
                std::memcpy(saved[i], rdram + (player_object + i * object_size + kContactAt - 0x80000000u), kContactSize);
                write16(rdram, player_object + i * object_size + object_interacting, 0xFFFF);
            }
        }
        // Objects touching player 2 (object 0 in its pass) keep what the
        // pass set; the others get theirs back.
        void keep_player2s(uint8_t* rdram) const {
            for (uint32_t i = 2; i < kObjects; i++) {
                if (read16(rdram, player_object + i * object_size + object_interacting) != 0) {
                    std::memcpy(rdram + (player_object + i * object_size + kContactAt - 0x80000000u), saved[i], kContactSize);
                }
            }
        }
    };
    static_assert(kContactAt % 4 == 0 && kContactSize % 4 == 0 && object_size % 4 == 0);

    std::atomic<bool> takeover_requested{ false };
    bool taken_over = false; // player 1 is player 2's Bomberman now, in its color

    // Player 2 becomes player 1 (take_over_player1): player 1's model slots
    // go back to the game and player 2's state is put in its place, for good;
    // its bombs and blasts are then player 1's.
    void take_over(uint8_t* rdram, recomp_context* ctx, const Places& at) {
        for (uint32_t obj = 0; obj < 2; obj++) {
            ctx->r4 = obj;
            at.free_object(rdram, ctx);
        }
        p2.state.load(rdram, at);
        p2.status = Status::Out;
        taken_over = true;
        for (bool& b : p2.bombs) {
            b = false;
        }
        for (bool& b : p2.blasts) {
            b = false;
        }
        log("takes player 1's place");
    }

    // Player 2 leaves: its model slots go back to the game.
    void leave(uint8_t* rdram, recomp_context* ctx, const Places& at, Status then) {
        as_player2(rdram, at, p2.state, [&] {
            for (uint32_t obj = 0; obj < 2; obj++) {
                ctx->r4 = obj;
                at.free_object(rdram, ctx);
            }
            // Nobody holds its bomb any more: that goes too.
            const uint32_t held = read16(rdram, at.held_bomb);
            if (held >= first_bomb && held < first_bomb + bomb_count) {
                ctx->r4 = held;
                at.free_object(rdram, ctx);
                write16(rdram, bomb_action(held - first_bomb), 0);
                write16(rdram, at.held_bomb, 0);
            }
        });
        p2.status = then;
        for (bool& b : p2.bombs) {
            b = false;
        }
        for (bool& b : p2.blasts) {
            b = false;
        }
        log(then == Status::Out ? "leaves" : "is down");
    }
}

// After the stage's damage (func_800239E4): player 2's collisions and
// damage. The game's collision pass runs again with player 2 in the player's
// place; it only sets who touches whom, so the other objects get the same
// again, and whatever touches player 2 now. Then the damage and pickups.
// After the stage's collision pass, for player 1.
extern "C" void bmh_coop_player1_collided(uint8_t* rdram, void* ctx) {
    (void)ctx;
    if (live()) {
        undo_other_blasts(rdram, false);
    }
}

extern "C" void bmh_coop_player2_damage(uint8_t* rdram, void* vctx) {
    recomp_context* ctx = static_cast<recomp_context*>(vctx);
    const Places* at = places();
    if (at == nullptr || !live() || read32(rdram, at->game_paused) != 0) {
        return;
    }
    // The values a pickup changes, for the debug log: player 2's bomb and
    // fire power, health and special bomb, then the shared gems and lives.
    auto pickup_values = [&](std::array<int, 6>& v) {
        const bool us = at != &jp_places;
        v = { byte_at(rdram, at->bomb_power), byte_at(rdram, at->bomb_power + 1), byte_at(rdram, at->health),
            byte_at(rdram, us ? 0x80165250 : 0x80165243), byte_at(rdram, us ? 0x80165241 : 0x8016523B), byte_at(rdram, at->lives) };
    };
    std::array<int, 6> before{}, after{};
    as_player2(rdram, *at, p2.state, [&] {
        for (uint32_t obj = 0; obj < 2; obj++) {
            write16(rdram, player_object + obj * object_size + object_interacting, 0xFFFF);
        }
        // The game's pass starts each frame with no object touching another
        // (func_80021B74), and an object already touching one is skipped
        // (func_800214B8). By player 2's pass, player 1's and the objects'
        // own (items side by side, a bomb by a wall) have linked many: those
        // would never touch player 2. Its pass gets the same clean start;
        // after it only the objects that touch player 2 keep the new links.
        SetAsideContacts contacts(rdram);
        at->collide(rdram, ctx);
        contacts.keep_player2s(rdram);
        undo_other_blasts(rdram, true);
        if (debug_positions()) {
            const int16_t with = (int16_t)read16(rdram, player_object + object_interacting);
            if (with != -1) {
                std::fprintf(stderr, "[BMH COOP] player 2 touches object %d (id 0x%X), type %d, damage state %d\n", with,
                    read16(rdram, player_object + with * object_size + 0xE4), byte_at(rdram, player_object + 0x10A),
                    (int16_t)read16(rdram, player_object + 0x108));
            }
        }
        pickup_values(before);
        at->damage(rdram, ctx);
        pickup_values(after);
    });
    if (bmh::debug_log_enabled() && before != after) {
        std::fprintf(stderr, "[BMH COOP] player 2's pickup or hit: bombs %d>%d fire %d>%d health %d>%d bomb type %d>%d gems %d>%d lives %d>%d\n",
            before[0], after[0], before[1], after[1], before[2], after[2], before[3], after[3], before[4], after[4], before[5], after[5]);
    }
}

extern "C" void bmh_coop_player2_update(uint8_t* rdram, void* vctx) {
    recomp_context* ctx = static_cast<recomp_context*>(vctx);
    const Places* at = places();
    if (at == nullptr) {
        return;
    }
    p2.updates++;
    if (read32(rdram, at->game_paused) == 0) {
        p1_standing.update(readf(rdram, player_object + 4));
    }

    // BMH_DEBUG_CLEAR=<updates>[:2]: a test clears the stage by its first
    // exit after that many of the stage's updates, as player 2 with ":2".
    static const auto debug_clear = [] {
        std::pair<int, bool> ret{ 0, false };
        if (const char* v = std::getenv("BMH_DEBUG_CLEAR"); v != nullptr) {
            ret.first = std::atoi(v);
            ret.second = std::strstr(v, ":2") != nullptr;
        }
        return ret;
    }();
    if (debug_clear.first > 0 && p2.updates == debug_clear.first && byte_at(rdram, at->exit_reason) == 0) {
        auto clear = [&] {
            ctx->r4 = 0;
            ctx->r5 = 1;
            at->clear(rdram, ctx);
        };
        log(debug_clear.second && live() ? "clears the stage (test)" : "sees player 1 clear the stage (test)");
        if (debug_clear.second && live()) {
            as_player2(rdram, *at, p2.state, clear);
        } else {
            clear();
        }
    }
    // BMH_DEBUG_DIE=<updates>: a test ends player 1's last life after that
    // many of the stage's updates (what the end of the dying animation does,
    // func_80069A54(1, 0), with no lives left), for the game over.
    static const int debug_die = [] {
        const char* v = std::getenv("BMH_DEBUG_DIE");
        return v != nullptr ? std::atoi(v) : 0;
    }();
    if (debug_die > 0 && p2.updates == debug_die && byte_at(rdram, at->exit_reason) == 0) {
        log("sees player 1 lose their last life (test)");
        byte_at(rdram, at->lives) = 0;
        byte_at(rdram, at->exit_reason) = 1;
        byte_at(rdram, at->exit_reason + 1) = 0;
    }
    // BMH_DEBUG_DOWN=<updates>: a test knocks player 2 out after that many
    // of the stage's updates, with player 1 holding remote bombs and two
    // keys (USA), to see them kept when player 2 comes back.
    static const int debug_down = [] {
        const char* v = std::getenv("BMH_DEBUG_DOWN");
        return v != nullptr ? std::atoi(v) : 0;
    }();
    if (debug_down > 0 && p2.updates == debug_down && live() && at != &jp_places) {
        byte_at(rdram, 0x80165250) = 3;
        byte_at(rdram, 0x80165242) = 2;
        byte_at(rdram, at->lives) = 3;
        log("is knocked out (test); player 1 has remote bombs and 2 keys");
        p2.down_updates = 0;
        leave(rdram, ctx, *at, Status::Down);
        return;
    }
    // BMH_DEBUG_FORM=<updates>:<form>: a test changes player 1's form after
    // that many of the stage's updates, as a Power Gear does (USA).
    static const std::pair<int, int> debug_form = [] {
        std::pair<int, int> ret{ 0, 0 };
        if (const char* v = std::getenv("BMH_DEBUG_FORM"); v != nullptr && std::strchr(v, ':') != nullptr) {
            ret = { std::atoi(v), std::atoi(std::strchr(v, ':') + 1) };
        }
        return ret;
    }();
    if (debug_form.first > 0 && p2.updates == debug_form.first && at != &jp_places) {
        log("sees player 1 change form (test)");
        ctx->r4 = debug_form.second;
        (at == &eu_places ? eu_func_80088A98 : us_func_80088A88)(rdram, ctx);
    }
    if (takeover_requested.exchange(false) && live()) {
        take_over(rdram, ctx, *at);
        return;
    }
    bmh::second_player::in_stage();
    if (!wanted(p2.updates)) {
        if (live()) {
            leave(rdram, ctx, *at, Status::Out);
        }
        p2.status = Status::Out;
        return;
    }
    if (read32(rdram, at->game_paused) != 0) {
        return;
    }
    switch (p2.status) {
        case Status::Out:
            if (p2.updates >= kJoinDelay) {
                join(rdram, ctx, *at, false);
            }
            return;
        case Status::Down:
            if (++p2.down_updates >= kBackDelay) {
                const uint8_t lives = byte_at(rdram, at->lives);
                if (lives > 0) {
                    byte_at(rdram, at->lives) = lives - 1;
                    join(rdram, ctx, *at, true);
                } else {
                    p2.status = Status::NoLives;
                    log("has no lives left");
                }
            }
            return;
        case Status::NoLives:
            return;
        case Status::Live:
            break;
    }

    // A Power Gear (or the like) changed the form mid-stage (func_80088A88):
    // its vehicle's code is loaded for both, and player 1 is made into it.
    // Player 2 comes back beside player 1 in it (the respawn sets the form's
    // vehicle up), so the two never run on another form's code.
    if (byte_at(rdram, at->form) != p2.form) {
        log("changes form with player 1");
        leave(rdram, ctx, *at, Status::Out);
        join(rdram, ctx, *at, true);
        return;
    }

    // The player's death ends the stage (func_80069A54(1, 0) at the end of
    // the dying animation) unless something already did.
    const uint8_t exit_before = byte_at(rdram, at->exit_reason);
    const ActiveController p1_input = save_active(rdram, *at);
    forget_free_bombs(rdram);
    bool was_free[bomb_count];
    for (uint32_t i = 0; i < bomb_count; i++) {
        was_free[i] = read16(rdram, bomb_action(i)) == 0;
    }
    const BlastsBefore blasts(rdram);
    as_player2(rdram, *at, p2.state, [&] {
        ActiveController input = port2(rdram, *at);
        keep_player2_in_view(rdram, input);
        load_active(rdram, *at, input);
        at->update(rdram, ctx);
        find_room(rdram);
    });
    blasts.mark_player2s(rdram);
    load_active(rdram, *at, p1_input);
    // A bomb object taken in player 2's update is player 2's.
    for (uint32_t i = 0; i < bomb_count; i++) {
        if (was_free[i] && read16(rdram, bomb_action(i)) != 0) {
            p2.bombs[i] = true;
        }
    }
    if (bmh::debug_log_enabled() && debug_positions() && p2.updates % debug_position_every() == 0) {
        // The snapshot holds the bytes in the game's order (big-endian).
        auto p2f = [&](uint32_t addr) {
            const uint8_t* b = p2.state.at_addr(*at, addr);
            uint32_t v = b == nullptr ? 0 : (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3];
            float f;
            std::memcpy(&f, &v, 4);
            return f;
        };
        std::fprintf(stderr, "[BMH COOP] at update %d: player 1 %.1f %.1f %.1f, player 2 %.1f %.1f %.1f\n", p2.updates,
            readf(rdram, player_object), readf(rdram, player_object + 4), readf(rdram, player_object + 8),
            p2f(player_object), p2f(player_object + 4), p2f(player_object + 8));
    }
    if (bmh::debug_log_enabled()) {
        static int last_health = -1;
        const uint8_t* h = p2.state.at_addr(*at, at->health);
        if (h != nullptr && *h != last_health) {
            last_health = *h;
            std::fprintf(stderr, "[BMH COOP] player 2 health %d, player 1 %d\n", *h, byte_at(rdram, at->health));
        }
    }

    if (exit_before == 0 && byte_at(rdram, at->exit_reason) == 1) {
        // Shared health: both are out of it, and the stage starts again for
        // a life, as when player 1 dies. Separate: only player 2 is down.
        if (!shared_health()) {
            byte_at(rdram, at->exit_reason) = 0;
            byte_at(rdram, at->exit_reason + 1) = 0;
            p2.down_updates = 0;
            leave(rdram, ctx, *at, Status::Down);
        }
    }
}

// The bombs' update (func_8007E454) moves a bomb being carried, thrown or
// kicked by the player's place and actions, so player 2's bombs are updated
// with player 2 in the player's place. At its start: player 1's bombs are
// set aside (their action 0, which the loop skips), the update runs for
// player 2's, then player 2's are set aside for the update the game is
// starting, for player 1's. At its end they are back.
namespace {
    bool in_bombs = false;
    uint16_t set_aside[bomb_count];
    bool p2_set_aside = false;

    // Sets aside the bombs that are (or aren't) player 2's; set_aside holds their actions.
    void set_bombs_aside(uint8_t* rdram, bool player2s) {
        for (uint32_t i = 0; i < bomb_count; i++) {
            set_aside[i] = 0;
            if (p2.bombs[i] == player2s) {
                set_aside[i] = read16(rdram, bomb_action(i));
                write16(rdram, bomb_action(i), 0);
            }
        }
    }
    void bring_bombs_back(uint8_t* rdram) {
        for (uint32_t i = 0; i < bomb_count; i++) {
            if (set_aside[i] != 0) {
                write16(rdram, bomb_action(i), set_aside[i]);
                set_aside[i] = 0;
            }
        }
    }
}

extern "C" void bmh_coop_bombs_begin(uint8_t* rdram, void* vctx) {
    recomp_context* ctx = static_cast<recomp_context*>(vctx);
    const Places* at = places();
    if (at == nullptr || in_bombs || !live()) {
        return;
    }
    forget_free_bombs(rdram);
    bool any = false;
    for (bool b : p2.bombs) {
        any = any || b;
    }
    if (!any) {
        return;
    }
    in_bombs = true;
    set_bombs_aside(rdram, false);
    const BlastsBefore blasts(rdram);
    as_player2(rdram, *at, p2.state, [&] {
        at->bombs(rdram, ctx);
    });
    blasts.mark_player2s(rdram);
    bring_bombs_back(rdram);
    forget_free_bombs(rdram);
    set_bombs_aside(rdram, true);
    p2_set_aside = true;
    in_bombs = false;
}

extern "C" void bmh_coop_bombs_end(uint8_t* rdram, void* ctx) {
    (void)ctx;
    if (!in_bombs && p2_set_aside) {
        p2_set_aside = false;
        bring_bombs_back(rdram);
    }
}

void bmh::coop::take_over_player1() {
    takeover_requested.store(true);
}

// The game draws twice for each picture shown (overlay_loader.cpp). With both counted, every picture
// shown had the player at the same turn: gone from a hit until the blinking was over.
void bmh::coop::count_blinks(uint8_t* rdram, bool shown) {
    const Places* at = places();
    if (at == nullptr) {
        return;
    }
    static uint8_t before[2][2]; // player, counter
    for (int i = 0; i < 2; i++) {
        uint8_t* counters[2] = { &byte_at(rdram, at->blinks[i]), p2.state.at_addr(*at, at->blinks[i]) };
        for (int player = 0; player < 2; player++) {
            if (counters[player] == nullptr) {
                continue;
            }
            if (!shown) {
                *counters[player] = before[player][i];
            }
            before[player][i] = *counters[player];
        }
    }
}

bool bmh::coop::hud_shown(uint8_t* rdram) {
    const Places* at = places();
    return at != nullptr && p2.status != Status::Out && !p2.state.bytes.empty() && byte_at(rdram, at->hud_shown) != 0;
}

void bmh::coop::draw_hud(uint8_t* rdram, recomp_context* ctx) {
    const Places* at = places();
    if (!hud_shown(rdram)) {
        return;
    }
    const int slide = bmh::hud::slide(rdram);
    // The HUD's sprites: health full and empty, bomb and fire.
    constexpr int kHealthFull = 0x15, kHealthEmpty = 0x16, kBomb = 0x17, kFire = 0x18;
    const uint8_t* p2_bombs = p2.state.at_addr(*at, at->bomb_power);
    const uint8_t* p2_health = p2.state.at_addr(*at, at->health);
    if (p2_bombs == nullptr || p2_health == nullptr) {
        return;
    }

    // Separate health: player 2's row under player 1's (x 30 on, every 12),
    // each numbered.
    if (!shared_health()) {
        const int max_health = (int8_t)byte_at(rdram, at->max_health);
        const int health = p2.status == Status::Live ? (int8_t)*p2_health : 0;
        const int y = 0x18 + 14 - slide;
        bmh::hud::draw_number(rdram, ctx, 1, 0x12, 0x18 + 4 - slide, 1);
        bmh::hud::draw_number(rdram, ctx, 2, 0x12, y + 4, 1);
        for (int i = 0; i < max_health; i++) {
            bmh::hud::draw_sprite(rdram, ctx, i < health ? kHealthFull : kHealthEmpty, 0x1E + i * 12, y);
        }
    }

    // Bomb and fire power: player 2's under player 1's (moved up in hud.cpp), each numbered.
    const int y = 0xC0 + slide;
    bmh::hud::draw_number(rdram, ctx, 1, 0xE2, y + 4 - kHudRow, 1);
    bmh::hud::draw_number(rdram, ctx, 2, 0xE2, y + 4, 1);
    bmh::hud::draw_sprite(rdram, ctx, kBomb, 0xF0, y);
    bmh::hud::draw_number(rdram, ctx, p2_bombs[0] + 1, 0xF4, y + 4, 1);
    bmh::hud::draw_sprite(rdram, ctx, kFire, 0x110, y);
    bmh::hud::draw_number(rdram, ctx, p2_bombs[1] + 1, 0x114, y + 4, 1);
}

// A stage loads: the game let go of every model, player 2's too.
extern "C" void bmh_coop_slots_cleared(uint8_t* rdram, void* ctx) {
    (void)rdram;
    (void)ctx;
    p2.status = Status::Out;
    p2.updates = 0;
    p1_standing = {};
}

extern "C" void bmh_coop_player2_draw(uint8_t* rdram, void* vctx, int pass) {
    recomp_context* ctx = static_cast<recomp_context*>(vctx);
    const Places* at = places();
    if (at == nullptr || !live()) {
        return;
    }
    as_player2(rdram, *at, p2.state, [&] {
        const uint32_t start = bmh::player_colors::display_list_head(rdram);
        bmh_object_player2(true);
        (pass == 0 ? at->draw : at->draw2)(rdram, ctx);
        bmh_object_player2(false);
        bmh::player_colors::recolor(rdram, 1, start);
    });
}

// After the shadows (func_8006E7CC, which draws the player's with
// func_8006E1B4(gPlayerObject, 0), then the other objects'): player 2's, in
// the shadows' render state, which the display list still has.
extern "C" void bmh_coop_player2_shadow(uint8_t* rdram, void* vctx) {
    recomp_context* ctx = static_cast<recomp_context*>(vctx);
    const Places* at = places();
    if (at == nullptr || !live()) {
        return;
    }
    as_player2(rdram, *at, p2.state, [&] {
        ctx->r4 = (int32_t)player_object;
        ctx->r5 = 0;
        at->shadow(rdram, ctx);
    });
}

// Player 1's draws: its color (src/game/player_colors.cpp).
namespace {
    uint32_t player1_draw_start = 0;
}

extern "C" void bmh_coop_player1_draw_begin(uint8_t* rdram, void* ctx) {
    (void)ctx;
    player1_draw_start = bmh::player_colors::display_list_head(rdram);
}

extern "C" void bmh_coop_player1_draw_end(uint8_t* rdram, void* ctx) {
    (void)ctx;
    if (player1_draw_start != 0) {
        bmh::player_colors::recolor(rdram, taken_over ? 1 : 0, player1_draw_start);
        player1_draw_start = 0;
    }
}

// Player 1's stick as it was, while their update runs on one held back (Keep Player 2 in View).
static ActiveController player1_stick;
static bool player1_stick_kept = false;

extern "C" void bmh_coop_before_player(uint8_t* rdram, void* ctx) {
    (void)ctx;
    // BMH_DEBUG_HURT=<updates>: a test has both players blink as after a hit, after that many updates.
    static int debug_hurt = [] {
        const char* v = std::getenv("BMH_DEBUG_HURT");
        return v != nullptr ? std::atoi(v) : 0;
    }();
    if (debug_hurt > 0 && --debug_hurt == 0) {
        constexpr uint32_t hurt_timer = player_object + 0x108; // s16: counts down, blinks from 60 to 2
        write16(rdram, hurt_timer, 60);
        if (const Places* at = places(); at != nullptr && live()) {
            as_player2(rdram, *at, p2.state, [&] { write16(rdram, hurt_timer, 60); });
        }
        log("and player 1 are hurt (test)");
    }
    if (const Places* at = places(); at != nullptr && live() && read32(rdram, at->game_paused) == 0) {
        player1_stick = save_active(rdram, *at);
        player1_stick_kept = true;
        keep_player2_with_player1(rdram, *at);
    }
    if (!probe_enabled()) {
        return;
    }
    before.assign(rdram, rdram + kRdram);
}

extern "C" void bmh_coop_after_player(uint8_t* rdram, void* ctx) {
    if (const Places* at = places(); at != nullptr && player1_stick_kept) {
        load_active(rdram, *at, player1_stick);
        player1_stick_kept = false;
    }
    if (!probe_enabled() || before.empty()) {
        return;
    }
    if (changed_count.empty()) {
        changed_count.assign(kRdram, 0);
    }
    // The player update's stack frames are below the caller's sp.
    const uint32_t sp = (uint32_t)static_cast<recomp_context*>(ctx)->r29 - 0x80000000u;
    for (size_t i = 0; i < kRdram; i += 8) {
        if (std::memcmp(&before[i], &rdram[i], 8) == 0) {
            continue;
        }
        for (size_t j = i; j < i + 8; j++) {
            if (before[j] != rdram[j] && !(j < sp && j + 0x4000 >= sp)) {
                // RDRAM is byte-swapped in words: report the game's address.
                changed_count[j ^ 3]++;
            }
        }
    }
    updates++;
    if (updates % 600 == 0) {
        print_ranges();
    }
}
