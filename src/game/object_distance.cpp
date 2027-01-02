// Object Draw Distance (Graphics tab): trees, items, enemies and the like, from further away.
//
// The game makes a level's objects as the point the camera looks at comes near them, and takes them away
// again past a second distance. Making them earlier would have enemies start earlier, too. So the ones made
// here are asleep: drawn as they start out, but nothing they do runs until they are as near as the game would
// have made them, and then they are as if it just had. Only their first update runs at once, as that's where many
// get their colors, their pose or their parts; the sounds it makes wait until they wake up. One that was awake and is left behind goes away as in
// the game and comes back asleep where it started, as the game would have it on the way back.
//
// The game has 64 places for objects, which its bombs, items and effects need as well, so some are always
// kept free, and the trees come first, then the nearest: the furthest one asleep makes room for a nearer one. The first
// places are left to the game, as a few stages expect what they made themselves there. Models are kept in a memory of 512 KB, watched the same way.
//
// It changes what's in the game's memory, so netplay uses the host's setting.
//
// Hooks (bmh.*.toml): bmh_objects_reset as a level's objects are set up, bmh_objects_far after the game's own
// making and taking away each update, bmh_object_kept and bmh_object_asleep in the loops that take away and run
// them, and bmh_object_sound at the start of the function that plays an object's sound.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "recomp.h"
#include "librecomp/overlays.hpp"

#include "bmh_config.h"
#include "bmh_context.h"
#include "bmh_debug_log.h"
#include "bmh_recomp_hooks.h"
#include "bmh_versions.h"

namespace {
    struct Addresses {
        uint32_t entries;   // a pointer to the level's objects: 16 bytes each, kind and place (s16) first
        uint32_t near2;     // s32: how near the game makes them, squared
        uint32_t kinds;     // 96 bytes for each kind; +20 and +24 the functions that make and update one
        uint32_t far_plane; // f32: how far the level is drawn
        uint32_t current;   // s32: the object being run
        uint32_t play_sound; // a function
        uint32_t heap_end;  // a pointer: how much of the models' memory is used
    };
    constexpr Addresses kUs = { 0x8017796C, 0x8017797C, 0x80124D90, 0x801779C8, 0x80177A60, 0x80017028, 0x8004A370 };
    constexpr Addresses kEu = { 0x8017796C, 0x8017797C, 0x80124DA0, 0x801779C8, 0x80177A60, 0x80017028, 0x8004A380 };
    constexpr Addresses kJp = { 0x8017795C, 0x8017796C, 0x80123A60, 0x801779E0, 0x80177A2C, 0x80016E28, 0x8004A210 };

    // The same in every version.
    constexpr uint32_t kAt = 0x8016E140;          // f32[3]: the point the camera looks at
    constexpr uint32_t kEye = 0x8016E14C;         // f32[3]: the camera's place
    constexpr uint32_t kObjects = 0x80154150;
    constexpr uint32_t kObjectSize = 0x150;
    constexpr uint32_t kObjectState = 0xA4;       // s16: 0 for a free place
    constexpr uint32_t kObjectKind = 0xE4;        // s16
    constexpr uint32_t kObjectEntry = 0xFC;       // s16: which of the level's it is
    constexpr uint32_t kEntryStates = 0x80165118; // u8 each, the low 2 bits: 1 to be made, 2 left behind, 3 made
    constexpr uint32_t kMaking = 0x80165100;      // a pointer to the entry copied to 8 bytes after it
    constexpr uint32_t kMade = 0x80165198;        // s32: the object made, or -1
    constexpr uint32_t kMakingEntry = 0x8016519C; // s32
    constexpr int kFirst = 14, kEnd = 78, kEntries = 128;
    constexpr int kFirstAsleep = 30; // the places from here on are for the ones asleep
    constexpr int kKeepFree = 24;    // no more are made when this many are left
    constexpr int kLetGo = 16;       // and the furthest goes when this many are left
    constexpr int kMostPlaces = 11;  // that one object takes

    // Kinds that are the same in every version.
    constexpr int kKeyDoor = 81; // its updates only show how many keys there are, and open it once the player is near
    constexpr int kTree = 108;   // stands there, and is seen from the furthest away

    struct Sleeper {
        int entry = -1; // -1: awake, or not one of these
        int lead = 0;   // the first of its group
        bool leaving = false; // the game may take it away
    };
    Sleeper sleepers[kEnd];
    bool any = false;

    // What an object's sound is played with: a0 to a3 and three more on the stack.
    struct Sound {
        int entry;
        int32_t arguments[7];
    };
    std::vector<Sound> sounds; // of the ones asleep
    int first_update_of = -1;  // the entry whose first update runs now

    gpr kseg0(uint32_t address) {
        return (gpr)(int32_t)address;
    }

    float read_float(uint8_t* rdram, uint32_t address) {
        const uint32_t bits = (uint32_t)MEM_W(0, kseg0(address));
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    const Addresses* addresses() {
        switch (bmh::running_version()) {
            case bmh::Version::US: return &kUs;
            case bmh::Version::EU: return &kEu;
            case bmh::Version::JP: return &kJp;
            default: return nullptr;
        }
    }

    gpr object(int slot) {
        return kseg0(kObjects + (uint32_t)slot * kObjectSize);
    }

    int entry_state(uint8_t* rdram, int entry) {
        return MEM_BU(entry, kseg0(kEntryStates)) & 3;
    }

    void set_entry_state(uint8_t* rdram, int entry, int state) {
        MEM_B(entry, kseg0(kEntryStates)) = (int8_t)((MEM_BU(entry, kseg0(kEntryStates)) & ~3) | state);
    }

    // Asleep, and still the object that was put to sleep.
    bool asleep(uint8_t* rdram, int slot) {
        if (!any || slot < kFirst || slot >= kEnd || sleepers[slot].entry < 0) {
            return false;
        }
        const Sleeper& s = sleepers[slot];
        return MEM_H(kObjectState, object(slot)) != 0 && MEM_H(kObjectState, object(s.lead)) != 0 &&
            MEM_H(kObjectEntry, object(s.lead)) == s.entry && entry_state(rdram, s.entry) == 3;
    }
}

extern "C" void bmh_objects_reset(void) {
    for (Sleeper& s : sleepers) {
        s.entry = -1;
    }
    any = false;
    sounds.clear();
    first_update_of = -1;
}

extern "C" int bmh_object_sound(uint8_t* rdram, void* context) {
    if (first_update_of < 0) {
        return 0;
    }
    recomp_context* ctx = static_cast<recomp_context*>(context);
    sounds.push_back({ first_update_of, { (int32_t)ctx->r4, (int32_t)ctx->r5, (int32_t)ctx->r6, (int32_t)ctx->r7,
        MEM_W(0x10, ctx->r29), MEM_W(0x14, ctx->r29), MEM_W(0x18, ctx->r29) } });
    ctx->r2 = -1;
    return 1;
}

extern "C" int bmh_object_asleep(uint8_t* rdram, int slot) {
    return asleep(rdram, slot) && MEM_H(kObjectKind, object(slot)) != kKeyDoor ? 1 : 0;
}

extern "C" int bmh_object_kept(uint8_t* rdram, int slot) {
    return asleep(rdram, slot) && !sleepers[slot].leaving ? 1 : 0;
}

extern "C" void bmh_objects_far(uint8_t* rdram, void* context) {
    const Addresses* at = addresses();
    if (at == nullptr) {
        return;
    }
    const uint32_t distance = bmh::config::get_object_distance();
    static const bool log = bmh::debug_log_enabled() && std::getenv("BMH_DEBUG_OBJECTS") != nullptr;
    if (distance == 0 && !any && !log) {
        return;
    }

    const float at_x = read_float(rdram, kAt), at_y = read_float(rdram, kAt + 4), at_z = read_float(rdram, kAt + 8);
    const uint32_t entries = (uint32_t)MEM_W(0, kseg0(at->entries));
    const float near2 = (float)(uint32_t)MEM_W(0, kseg0(at->near2));
    const auto distance2 = [&](int entry) {
        const gpr e = kseg0(entries + (uint32_t)entry * 16);
        const float x = MEM_H(2, e) - at_x, y = MEM_H(4, e) - at_y, z = MEM_H(6, e) - at_z;
        return x * x + y * y + z * z;
    };

    // Those near enough now wake up; the game runs them from its next update, as after making them itself.
    any = std::any_of(sleepers + kFirst, sleepers + kEnd, [](const Sleeper& s) { return s.entry >= 0; });
    int free = 0;
    for (int slot = kFirst; slot < kEnd; slot++) {
        Sleeper& s = sleepers[slot];
        if (s.entry >= 0 && s.lead == slot && !sounds.empty()) {
            const bool gone = !asleep(rdram, slot);
            const bool wakes = !gone && (distance == 0 || distance2(s.entry) <= near2);
            for (size_t i = 0; (gone || wakes) && i < sounds.size();) {
                if (sounds[i].entry != s.entry) {
                    i++;
                    continue;
                }
                const Sound sound = sounds[i];
                sounds.erase(sounds.begin() + i);
                if (wakes) {
                    bmh::CallContext ctx(*static_cast<const recomp_context*>(context));
                    ctx->r29 = ADD32(ctx->r29, -0x20);
                    ctx->r4 = sound.arguments[0];
                    ctx->r5 = sound.arguments[1];
                    ctx->r6 = sound.arguments[2];
                    ctx->r7 = sound.arguments[3];
                    for (int j = 4; j < 7; j++) {
                        MEM_W(j * 4, ctx->r29) = sound.arguments[j];
                    }
                    LOOKUP_FUNC((int32_t)at->play_sound)(rdram, &ctx);
                }
            }
        }
        if (s.entry >= 0 && (distance == 0 || !asleep(rdram, slot) || distance2(s.entry) <= near2)) {
            s.entry = -1;
        }
        s.leaving = false;
        free += MEM_H(kObjectState, object(slot)) == 0;
    }

    if (log) {
        static int updates = 0;
        if (updates++ % 60 == 0) {
            int count = 0, waiting = 0, sleeping = 0;
            for (int i = 0; i < kEntries && MEM_H(0, kseg0(entries + i * 16)) != -1; i++) {
                count++;
                waiting += entry_state(rdram, i) == 1;
            }
            for (int slot = kFirst; slot < kEnd; slot++) {
                sleeping += asleep(rdram, slot) && sleepers[slot].lead == slot;
            }
            printf("[BMH OBJECTS] of the level's %d: %d not made, %d asleep; places free %d; near %.0f, far plane %.0f, heap %d KB\n",
                count, waiting, sleeping, free, std::sqrt(near2), read_float(rdram, at->far_plane),
                (int)(((uint32_t)MEM_W(0, kseg0(at->heap_end)) - 0x80380000u) >> 10));
            if (std::atoi(std::getenv("BMH_DEBUG_OBJECTS")) == 3) {
                for (int i = 0; i < count; i++) {
                    printf("[BMH OBJECT] %d kind %d state %d at %.0f: %d %d %d\n", i, MEM_H(0, kseg0(entries + i * 16)), entry_state(rdram, i),
                        std::sqrt(distance2(i)), MEM_H(2, kseg0(entries + i * 16)), MEM_H(4, kseg0(entries + i * 16)), MEM_H(6, kseg0(entries + i * 16)));
                }
            }
            fflush(stdout);
        }
    }
    if (distance == 0) {
        return;
    }

    // Twice as far, or as far as the level's fog lets one see: the objects have none, and would hang there
    // bright where the terrain is gone. That's from the camera, and these distances are from what it looks at.
    float ahead = 0.0f;
    for (int i = 0; i < 3; i++) {
        const float d = read_float(rdram, kAt + i * 4) - read_float(rdram, kEye + i * 4);
        ahead += d * d;
    }
    const float far_plane = std::max(bmh_fog_reach(rdram) - std::sqrt(ahead), std::sqrt(near2));
    const float far = distance == 1 ? std::min(std::sqrt(near2) * 2, far_plane) : far_plane;
    struct Candidate {
        float distance2;
        int entry;
        bool tree;
    };
    const auto is_tree = [&](int entry) { return MEM_H(0, kseg0(entries + (uint32_t)entry * 16)) == kTree; };
    std::vector<Candidate> candidates;
    for (int i = 0; i < kEntries && MEM_H(0, kseg0(entries + i * 16)) != -1; i++) {
        if (entry_state(rdram, i) == 1) {
            const float d = distance2(i);
            if (d > near2 && d <= far * far) {
                candidates.push_back({ d, i, is_tree(i) });
            }
        }
    }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        if (a.tree != b.tree) {
            return a.tree;
        }
        return a.distance2 != b.distance2 ? a.distance2 < b.distance2 : a.entry < b.entry;
    });

    // The game takes the ones that are leaving away in its next update.
    const auto leave = [&](int entry) {
        for (int slot = kFirst; slot < kEnd; slot++) {
            if (sleepers[slot].entry == entry) {
                sleepers[slot].leaving = true;
            }
        }
    };
    Candidate furthest = { 0, -1, false }; // but for the trees
    for (int slot = kFirst; slot < kEnd; slot++) {
        const Sleeper& s = sleepers[slot];
        if (s.entry >= 0 && s.lead == slot && (MEM_B(4, kseg0(at->kinds + (uint32_t)MEM_H(0, kseg0(entries + (uint32_t)s.entry * 16)) * 96)) & 1) == 0) {
            const float d = distance2(s.entry);
            if (d > furthest.distance2 && !is_tree(s.entry)) {
                furthest = { d, s.entry, false };
            }
            if (d > far * far * 1.3f) {
                leave(s.entry);
            }
        }
    }
    if (free < kLetGo && furthest.entry >= 0) {
        leave(furthest.entry);
    }

    for (const Candidate& c : candidates) {
        int free_places = 0;
        for (int slot = kFirstAsleep; slot < kEnd; slot++) {
            free_places += MEM_H(kObjectState, object(slot)) == 0;
        }
        if (free <= kKeepFree || free_places < kMostPlaces) {
            if (furthest.entry >= 0 && (c.tree || c.distance2 < furthest.distance2 * 0.8f)) {
                leave(furthest.entry);
            }
            break;
        }
        if ((uint32_t)MEM_W(0, kseg0(at->heap_end)) >= 0x80380000u + 0x60000) {
            break;
        }
        bool used[kEnd];
        for (int slot = kFirst; slot < kEnd; slot++) {
            used[slot] = MEM_H(kObjectState, object(slot)) != 0;
        }
        const gpr entry = kseg0(entries + (uint32_t)c.entry * 16);
        for (int i = 0; i < 16; i += 2) {
            MEM_H(8 + i, kseg0(kMaking)) = MEM_H(i, entry);
        }
        MEM_W(0, kseg0(kMaking)) = (int32_t)(kMaking + 8);
        MEM_W(0, kseg0(kMade)) = -1;
        MEM_W(0, kseg0(kMakingEntry)) = c.entry;
        const int kind = MEM_H(0, entry);
        // It takes the first places that are free.
        for (int slot = kFirst; slot < kFirstAsleep; slot++) {
            if (!used[slot]) {
                MEM_H(kObjectState, object(slot)) = 1;
            }
        }
        bmh::CallContext ctx(*static_cast<const recomp_context*>(context));
        static const bool check = log && std::atoi(std::getenv("BMH_DEBUG_OBJECTS")) == 2;
        static std::vector<uint8_t> before;
        if (check) {
            before.assign(rdram, rdram + 0x800000);
        }
        LOOKUP_FUNC(MEM_W(20, kseg0(at->kinds + (uint32_t)kind * 96)))(rdram, &ctx);
        const int made = MEM_W(0, kseg0(kMade));
        if (made >= kFirst && made < kEnd) {
            MEM_H(kObjectEntry, object(made)) = (int16_t)c.entry;
            set_entry_state(rdram, c.entry, 3);
            // The first update, of the parts it makes as well.
            const int32_t current = MEM_W(0, kseg0(at->current));
            first_update_of = c.entry;
            for (int slot = kFirstAsleep; slot < kEnd; slot++) {
                if (!used[slot] && MEM_H(kObjectState, object(slot)) != 0) {
                    MEM_W(0, kseg0(at->current)) = slot;
                    ctx.set(*static_cast<const recomp_context*>(context));
                    LOOKUP_FUNC(MEM_W(24, kseg0(at->kinds + (uint32_t)MEM_H(kObjectKind, object(slot)) * 96)))(rdram, &ctx);
                }
            }
            first_update_of = -1;
            MEM_W(0, kseg0(at->current)) = current;
        }
        for (int slot = kFirst; slot < kFirstAsleep; slot++) {
            if (!used[slot]) {
                MEM_H(kObjectState, object(slot)) = 0;
            }
        }
        if (check) {
            printf("[BMH OBJECTS] made %d (kind %d) at %.0f: %d; changed", c.entry, kind, std::sqrt(c.distance2), made);
            for (uint32_t a = 0; a < 0x800000; a += 4) {
                if (std::memcmp(&before[a], &rdram[a], 4) != 0 && !(a >= 0x154150 && a < 0x154150 + 0x150 * 142) && a < 0x380000 &&
                    !(a >= 0x165290 && a < 0x16E100) && !(a >= 0x165100 && a < 0x1651A0)) {
                    printf(" %X", 0x80000000u + a);
                }
            }
            printf("\n");
            fflush(stdout);
        }
        if (made < kFirst || made >= kEnd) {
            continue;
        }
        for (int slot = kFirst; slot < kEnd; slot++) {
            if (!used[slot] && MEM_H(kObjectState, object(slot)) != 0) {
                sleepers[slot] = { c.entry, made, false };
                free--;
            }
        }
        any = true;
    }
}
