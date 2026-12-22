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
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "recomp.h"

#include "bmh_recomp_hooks.h"
#include "bmh_debug_log.h"
#include "bmh_second_player.h"
#include "bmh_versions.h"

extern "C" void us_func_80087994(uint8_t* rdram, recomp_context* ctx); // the player's update
extern "C" void us_func_80087C58(uint8_t* rdram, recomp_context* ctx); // the player's draw
extern "C" void us_func_80087D70(uint8_t* rdram, recomp_context* ctx); // its second draw pass
extern "C" void us_func_80088694(uint8_t* rdram, recomp_context* ctx); // the player's respawn
extern "C" void us_func_8001A928(uint8_t* rdram, recomp_context* ctx); // frees an object's model slots
extern "C" void jp_func_80087A24(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_80087CE8(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_80087E00(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_80088638(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_8001A728(uint8_t* rdram, recomp_context* ctx);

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
        GameFunc update, draw, draw2, respawn, free_object;
        // The player's own state. Not the heap: each player's model and
        // animation instances are its own allocations.
        Range state[5];
        uint32_t active_button, active_pressed, active_stick_x, active_stick_y, active_dir, active_dir_pressed;
        uint32_t camera_type, view_rot_y, game_paused;
    };

    const Places us_places = {
        us_func_80087994, us_func_80087C58, us_func_80087D70, us_func_80088694, us_func_8001A928,
        {
            { 0x80154150, 2 * 0x150 }, // gObjects[0..1]
            { 0x8016523F, 2 },         // bomb and fire power
            { 0x80165244, 1 },         // health
            { 0x801651A0, 0x40 },      // ground and physics (func_80087E14)
            { 0x80177550, 0x40 },      // the player's matrix
        },
        0x8016E37E, 0x8016E384, 0x8016E38C, 0x8016E394, 0x8016E39C, 0x8016E3A0,
        0x801765EC, 0x8016E15C, 0x801765F4,
    };
    const Places jp_places = {
        jp_func_80087A24, jp_func_80087CE8, jp_func_80087E00, jp_func_80088638, jp_func_8001A728,
        {
            { 0x80154150, 2 * 0x150 },
            { 0x80165239, 2 },
            { 0x8016523E, 1 },
            { 0x801651A0, 0x40 },
            { 0x80177540, 0x40 },
        },
        0x8016E37E, 0x8016E382, 0x8016E388, 0x8016E390, 0x8016E398, 0x8016E3A0,
        0x801765E4, 0x8016E15C, 0x801765EC,
    };

    // The game's per-port controller arrays (UpdateControllers), the same in both.
    constexpr uint32_t cont_curr_button = 0x8016E290;   // u16[4]
    constexpr uint32_t cont_button_pressed = 0x8016E2B0;
    constexpr uint32_t cont_stick_x = 0x8016E2BC;       // s8[4]
    constexpr uint32_t cont_stick_y = 0x8016E2C4;
    constexpr uint32_t cont_curr_dir = 0x8016E2D0;      // u16[4]
    constexpr uint32_t cont_dir_pressed = 0x8016E2F0;
    constexpr uint32_t player_object = 0x80154150;     // gObjects[0]; Pos first

    const Places* places() {
        switch (bmh::running_version()) {
            case bmh::Version::US: return &us_places;
            case bmh::Version::JP: return &jp_places;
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
            const float c = std::cos(angle), s = std::sin(angle);
            const float x = a.x, y = a.y;
            a.x = c * x + s * y;
            a.y = -s * x + c * y;
        }
        return a;
    }

    // Swaps player 2 in for a call and back out.
    template <typename F>
    void as_player2(uint8_t* rdram, const Places& at, Snapshot& p2, F&& run) {
        Snapshot p1;
        p1.save(rdram, at);
        p2.load(rdram, at);
        run();
        p2.save(rdram, at);
        p1.load(rdram, at);
    }

    // Player 2 joins once the stage has run this many updates.
    constexpr int kJoinDelay = 30;

    struct Player2 {
        bool live = false;
        int updates = 0; // in this stage
        Snapshot state;
    } p2;

    // Player 2 joins: the game's respawn, run in its place, places it at the
    // stage's start (a little to the side) with its own model slots.
    void join(uint8_t* rdram, recomp_context* ctx, const Places& at) {
        Snapshot p1;
        p1.save(rdram, at);
        // Player 2 starts from player 1's state, minus player 1's model and
        // animation slots, or the respawn would free them.
        for (uint32_t obj = 0; obj < 2; obj++) {
            for (uint32_t i = 0; i < 8; i++) {
                write16(rdram, player_object + obj * 0x150 + 0x140 + i * 2, 0xFFFF);
            }
        }
        at.respawn(rdram, ctx);
        writef(rdram, player_object, readf(rdram, player_object) + 100.0f);
        p2.state.save(rdram, at);
        p1.load(rdram, at);
        p2.live = true;
        if (bmh::debug_log_enabled()) {
            std::fprintf(stderr, "[BMH COOP] player 2 joins\n");
        }
    }

    // Player 2 leaves: its model slots go back to the game.
    void leave(uint8_t* rdram, recomp_context* ctx, const Places& at) {
        as_player2(rdram, at, p2.state, [&] {
            for (uint32_t obj = 0; obj < 2; obj++) {
                ctx->r4 = obj;
                at.free_object(rdram, ctx);
            }
        });
        p2.live = false;
        if (bmh::debug_log_enabled()) {
            std::fprintf(stderr, "[BMH COOP] player 2 leaves\n");
        }
    }
}

extern "C" void bmh_coop_player2_update(uint8_t* rdram, void* vctx) {
    recomp_context* ctx = static_cast<recomp_context*>(vctx);
    const Places* at = places();
    if (at == nullptr) {
        return;
    }
    p2.updates++;

    if (!wanted(p2.updates)) {
        if (p2.live) {
            leave(rdram, ctx, *at);
        }
        return;
    }
    if (read32(rdram, at->game_paused) != 0) {
        return;
    }
    if (!p2.live) {
        if (p2.updates >= kJoinDelay) {
            join(rdram, ctx, *at);
        }
        return;
    }
    const ActiveController p1_input = save_active(rdram, *at);
    as_player2(rdram, *at, p2.state, [&] {
        load_active(rdram, *at, port2(rdram, *at));
        at->update(rdram, ctx);
    });
    load_active(rdram, *at, p1_input);
}

// A stage loads: the game let go of every model, player 2's too.
extern "C" void bmh_coop_slots_cleared(uint8_t* rdram, void* ctx) {
    (void)rdram;
    (void)ctx;
    p2.live = false;
    p2.updates = 0;
}

extern "C" void bmh_coop_player2_draw(uint8_t* rdram, void* vctx, int pass) {
    recomp_context* ctx = static_cast<recomp_context*>(vctx);
    const Places* at = places();
    if (at == nullptr || !p2.live) {
        return;
    }
    as_player2(rdram, *at, p2.state, [&] {
        (pass == 0 ? at->draw : at->draw2)(rdram, ctx);
    });
}

extern "C" void bmh_coop_before_player(uint8_t* rdram, void* ctx) {
    (void)ctx;
    if (!probe_enabled()) {
        return;
    }
    before.assign(rdram, rdram + kRdram);
}

extern "C" void bmh_coop_after_player(uint8_t* rdram, void* ctx) {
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
