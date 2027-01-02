// The terrain in widescreen. A level's scenery is a grid of blocks, 960 units
// wide each. The game draws the ones in a box around the point the camera
// looks at, often only one block to each side, whichever way the camera is
// turned: enough for a 4:3 TV most of the time, but walls and ground went
// missing in a wider window. It has 64 objects to draw blocks with, and few
// levels have that many blocks.
//
// So the blocks outside the box are drawn as well, as far as the level can be
// seen (its far plane, where its fog ends). The game's own come first, then the
// nearest, in case there are too many.
//
// Terrain Draw Distance (Graphics tab) moves that far plane back in the levels
// where it's close, and the fog with it. The N64 sets fog by depth, and most of
// depth's range lies close to the camera wherever the far plane is, so the fog's
// factors are worked out anew to have it as thick at the new distance as it was
// at the old one. The game's own values stay as they are in memory.
//
// Hooks (bmh.*.toml): bmh_terrain_pick at the start of the function that lists
// the blocks to draw, instead of the rest of it; bmh_far_plane as the scene's
// draw reads the far plane for the camera; bmh_terrain_fog as the terrain's fog
// factors are put in the display list. The list is the same at any window
// size, so netplay's PCs agree.
//
// bmh_near_plane is for what's too near the camera to be drawn: one story scene
// has that outside a 4:3 view, but in sight in widescreen.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "recomp.h"
#include "bmh_config.h"
#include "bmh_recomp_hooks.h"
#include "bmh_versions.h"

namespace {
    constexpr int kMostBlocks = 64;
    constexpr float kBlockSize = 960.0f;
    constexpr float kBlockRadius = 832.0f; // from its middle to a corner
    constexpr uint32_t kEye = 0x8016E14C; // the camera's place, f32[3], every version

    struct Addresses {
        uint32_t list;                      // s32[64]: a block's number from 1, or 0
        uint32_t count_x, count_y, count_z; // s16
        uint32_t one_model;                 // u8: a block is one model (its first byte), not up to three (the next)
        uint32_t blocks;                    // a pointer to 16 bytes for each
        uint32_t origin_x, origin_y, origin_z; // s16
        uint32_t far_plane;                 // f32
        uint32_t fog;                       // u8: 0 for none
        uint32_t fog_start, fog_end;        // s16: in depth, of 1000
    };
    constexpr Addresses kUs = { // Europe too
        0x801777F0, 0x80177910, 0x80177914, 0x80177918, 0x80177928, 0x8017794C,
        0x80177788, 0x80177798, 0x801777A8, 0x801779C8,
        0x8017792C, 0x80177944, 0x80177948,
    };
    constexpr Addresses kJp = {
        0x801777B8, 0x801778F4, 0x801778F8, 0x801778FC, 0x80177908, 0x8017793C,
        0x801777B0, 0x801778B8, 0x801778C0, 0x801779E0,
        0x8017790A, 0x8017792C, 0x80177934,
    };

    gpr kseg0(uint32_t address) {
        return (gpr)(int32_t)address;
    }

    float read_float(uint8_t* rdram, uint32_t address) {
        const uint32_t bits = (uint32_t)MEM_W(0, kseg0(address));
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    const Addresses& addresses() {
        return bmh::running_version() == bmh::Version::JP ? kJp : kUs;
    }

    constexpr float kNearPlane = 100.0f; // the game's, in every level
    constexpr uint32_t kLevelUs = 0x8016E428, kLevelJp = 0x8016E420; // s32
    constexpr int kPrisonScene = 134; // the princess lies with her feet to the camera

    // The screen's depth, -1 to 1, is base - scale / distance.
    struct Depth {
        float base, scale;
        Depth(float far_plane, float near_plane) {
            base = (far_plane + near_plane) / (far_plane - near_plane);
            scale = 2.0f * far_plane * near_plane / (far_plane - near_plane);
        }
    };

    // Fog is depth * multiplier + offset, from 0 to 255: at this distance as much as it was at the same
    // part of the way to the level's own far plane.
    struct Fog {
        float multiplier, offset;
        Fog(float own_multiplier, float own_offset, float level, float moved, float near_plane)
            : multiplier(own_multiplier), offset(own_offset) {
            if (moved > level || near_plane != kNearPlane) {
                const Depth from(level, kNearPlane), to(moved, near_plane);
                // What the N64's numbers hold.
                multiplier = std::min(own_multiplier * from.scale * (moved / level) / to.scale, 32000.0f);
                // The same where it's half thick, which also holds when the multiplier had to be less.
                const float half = from.scale / (from.base - (127.5f - own_offset) / own_multiplier) * (moved / level);
                offset = 127.5f - multiplier * (to.base - to.scale / half);
            }
        }
    };
}

extern "C" float bmh_far_plane(float level) {
    constexpr float open = 20000.0f; // most levels'
    const uint32_t distance = bmh::config::get_terrain_distance();
    if (distance == 0 || !(level > 0.0f && level < open)) {
        return level;
    }
    return distance == 1 ? std::min(level * 2.0f, open) : open;
}

extern "C" float bmh_near_plane(uint8_t* rdram) {
    const int level = MEM_W(0, kseg0(bmh::running_version() == bmh::Version::JP ? kLevelJp : kLevelUs));
    return level == kPrisonScene ? 10.0f : kNearPlane;
}

// Both factors, s16 each, as in the display list.
extern "C" int32_t bmh_terrain_fog(uint8_t* rdram, int32_t factors) {
    const float level = read_float(rdram, addresses().far_plane);
    const float moved = bmh_far_plane(level);
    const float multiplier = (int16_t)(factors >> 16), offset = (int16_t)factors;
    const float near_plane = bmh_near_plane(rdram);
    if ((!(moved > level) && near_plane == kNearPlane) || multiplier <= 0.0f) {
        return factors;
    }
    const Fog fog(multiplier, offset, level, moved, near_plane);
    const int32_t m = (int32_t)std::lround(fog.multiplier);
    const int32_t o = (int32_t)std::clamp(std::lround(fog.offset), -32768l, 32767l);
    return (int32_t)((uint32_t)m << 16 | ((uint32_t)o & 0xFFFF));
}

// How far from the camera the terrain can still be told from its fog: to where that is two thirds thick.
extern "C" float bmh_fog_reach(uint8_t* rdram) {
    const Addresses& at = addresses();
    const float level = read_float(rdram, at.far_plane);
    const float moved = bmh_far_plane(level);
    const float start = MEM_H(0, kseg0(at.fog_start)), end = MEM_H(0, kseg0(at.fog_end));
    if (MEM_BU(0, kseg0(at.fog)) == 0 || !(end > start) || !(level > 0.0f)) {
        return moved;
    }
    const Fog fog(128000.0f / (end - start), (500.0f - start) * 256.0f / (end - start), level, moved, bmh_near_plane(rdram));
    const Depth depth(moved, bmh_near_plane(rdram));
    const float left = depth.base - (170.0f - fog.offset) / fog.multiplier;
    return left > depth.scale / moved ? depth.scale / left : moved;
}

// The block the camera looks at in a0 to a2; how many more to its left in a3,
// then to its right, below, above, in front (-z) and behind on the stack.
extern "C" int bmh_terrain_pick(uint8_t* rdram, void* context) {
    const recomp_context* ctx = static_cast<const recomp_context*>(context);
    const Addresses& at = addresses();

    const int middle[3] = { (int32_t)ctx->r4, (int32_t)ctx->r5, (int32_t)ctx->r6 };
    int low[3], high[3];
    for (int i = 0; i < 3; i++) {
        low[i] = middle[i] - (i == 0 ? (int32_t)ctx->r7 : MEM_W(0x10 + (i * 2 - 1) * 4, ctx->r29));
        high[i] = middle[i] + MEM_W(0x10 + i * 2 * 4, ctx->r29);
    }
    const int count[3] = { MEM_H(0, kseg0(at.count_x)), MEM_H(0, kseg0(at.count_y)), MEM_H(0, kseg0(at.count_z)) };
    const int origin[3] = { MEM_H(0, kseg0(at.origin_x)), MEM_H(0, kseg0(at.origin_y)), MEM_H(0, kseg0(at.origin_z)) };
    const uint32_t blocks = (uint32_t)MEM_W(0, kseg0(at.blocks));
    const bool one_model = MEM_BU(0, kseg0(at.one_model)) != 0;
    const float farthest = bmh_far_plane(read_float(rdram, at.far_plane)) + kBlockRadius;
    float eye[3];
    for (int i = 0; i < 3; i++) {
        eye[i] = read_float(rdram, kEye + i * 4);
    }

    struct Extra {
        float distance; // squared
        int number;
    };
    static std::vector<int> picked;
    static std::vector<Extra> extras;
    picked.clear();
    extras.clear();
    // In the game's order.
    for (int z = 0; z < count[2]; z++) {
        for (int x = 0; x < count[0]; x++) {
            for (int y = 0; y < count[1]; y++) {
                const int number = (y * count[2] + z) * count[0] + x;
                const gpr block = kseg0(blocks + number * 16);
                const bool empty = one_model ? MEM_BU(0, block) == 0xFF
                    : MEM_BU(1, block) == 0xFF && MEM_BU(2, block) == 0xFF && MEM_BU(3, block) == 0xFF;
                if (empty) {
                    continue;
                }
                const int place[3] = { x, y, z };
                bool in_box = true;
                float distance = 0.0f;
                for (int i = 0; i < 3; i++) {
                    in_box = in_box && place[i] >= low[i] && place[i] <= high[i];
                    const float away = (float)origin[i] + ((float)place[i] + 0.5f) * kBlockSize - eye[i];
                    distance += away * away;
                }
                if (in_box) {
                    picked.push_back(number);
                }
                else if (distance < farthest * farthest) {
                    extras.push_back({ distance, number });
                }
            }
        }
    }
    std::sort(extras.begin(), extras.end(), [](const Extra& a, const Extra& b) {
        return a.distance != b.distance ? a.distance < b.distance : a.number < b.number;
    });
    for (const Extra& extra : extras) {
        picked.push_back(extra.number);
    }
    static const bool log = std::getenv("BMH_DEBUG_OBJECTS") != nullptr;
    static int updates = 0;
    if (log && updates++ % 60 == 0) {
        int all = 0;
        for (int i = 0; i < count[0] * count[1] * count[2]; i++) {
            const gpr block = kseg0(blocks + i * 16);
            all += one_model ? MEM_BU(0, block) != 0xFF : (MEM_BU(1, block) & MEM_BU(2, block) & MEM_BU(3, block)) != 0xFF;
        }
        printf("[BMH TERRAIN] blocks %d of %d in sight, %d drawn; %d by %d by %d, models %d, far %.0f, fog %d from %d to %d, seen to %.0f\n", (int)picked.size(), all,
            std::min((int)picked.size(), kMostBlocks), count[0], count[1], count[2], one_model ? 1 : 3, farthest,
            MEM_BU(0, kseg0(at.fog)), MEM_H(0, kseg0(at.fog_start)), MEM_H(0, kseg0(at.fog_end)), bmh_fog_reach(rdram));
        fflush(stdout);
    }
    for (int i = 0; i < kMostBlocks; i++) {
        MEM_W(i * 4, kseg0(at.list)) = i < (int)picked.size() ? picked[i] + 1 : 0;
    }
    return 1;
}
