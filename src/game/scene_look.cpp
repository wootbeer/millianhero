// Field of View and Glow (Graphics tab).
//
// Field of View: the angle the scene's camera takes in from top to bottom, in place of the game's 50 degrees, as
// it hands it to guPerspective.
//
// Shadows: the game's are marked for RT64, which draws them as the setting says. The marks are the same whatever it
// is, since they're in the game's memory, which has to be the same for both players online.
//
// Glow: explosions and pickups light up what's around them (RT64's scene effects). Which ones there are is read
// from the game's objects after each frame it builds; nothing in its memory changes, so it's each player's own.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "recomp.h"
#include "rt64_extended_gbi.h"
#include "rt64_screen_filter.h"

#include "bmh_config.h"
#include "bmh_recomp_hooks.h"
#include "bmh_scene_look.h"

namespace {
    // The same in every version.
    constexpr uint32_t kAt = 0x8016E140;    // f32[3]: the point the camera looks at
    constexpr uint32_t kObjects = 0x80154150;
    constexpr uint32_t kObjectSize = 0x150;
    constexpr uint32_t kObjectScale = 0x0C; // f32[3]
    constexpr uint32_t kObjectState = 0xA4; // s16: 0 for a free place
    constexpr uint32_t kObjectKind = 0xE4;  // s16
    constexpr int kObjectCount = 78;

    constexpr int kBlast = 15;              // a bomb going off
    constexpr int kFirstPickup = 32, kLastPickup = 56;

    // Whether the frame being built has the 3D scene: menus use the same objects for other things.
    bool scene_drawn = false;
    bool lights_set = false;
    bool shadow_marked = false;

    constexpr uint32_t kDisplayListHead = 0x8016E0FC; // gMasterDisplayList, every version

    void mark_shadow(uint8_t* rdram, uint32_t mode) {
        const gpr at = (gpr)(int32_t)kDisplayListHead;
        const gpr head = (gpr)MEM_W(0, at);
        MEM_W(0, head) = 0x00525464; // gEXEnable (src/game/hud.cpp)
        MEM_W(4, head) = 0x10000064;
        MEM_W(8, head) = 0x6400000F; // gEXForceTrueBilerp
        MEM_W(12, head) = (int32_t)mode;
        MEM_W(0, at) = (int32_t)((uint32_t)head + 16);
    }

    float read_float(uint8_t* rdram, uint32_t address) {
        const uint32_t bits = (uint32_t)MEM_W(0, (gpr)(int32_t)address);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    struct Color {
        float r, g, b;
    };

    Color pickup_color(int kind) {
        switch (kind) {
        case 33: // fire
            return { 1.0f, 0.5f, 0.2f };
        case 35: case 36: case 51: // health
            return { 1.0f, 0.45f, 0.5f };
        case 37: case 49: // gems
            return { 0.4f, 0.75f, 1.0f };
        case 44: case 48: case 56: // keys, gold
            return { 1.0f, 0.85f, 0.35f };
        default:
            return { 0.8f, 0.85f, 1.0f };
        }
    }
}

extern "C" int32_t bmh_field_of_view(int32_t bits) {
    scene_drawn = true;
    const float degrees = bmh::config::get_field_of_view();
    if (degrees == 50.0f) { // the game's
        return bits;
    }
    std::memcpy(&bits, &degrees, sizeof(bits));
    return bits;
}

// Just before the display list of an object's shadow, by its shape (1 round, else square), and at the function's end.
extern "C" void bmh_shadow_begin(uint8_t* rdram, int32_t shape) {
    mark_shadow(rdram, shape == 1 ? G_EX_SHADOW_ROUND : G_EX_SHADOW_SQUARE);
    shadow_marked = true;
}

extern "C" void bmh_shadow_end(uint8_t* rdram) {
    if (shadow_marked) { // some objects have none
        mark_shadow(rdram, 0);
        shadow_marked = false;
    }
}

void bmh::update_glow(uint8_t* rdram) {
    const uint32_t setting = bmh::config::get_glow();
    const bool scene = scene_drawn;
    scene_drawn = false;
    // Without the 3D scene it's a menu, and the filter is for all of it.
    RT64::setScreenFilterOverlayOnly(scene && bmh::config::get_screen_filter_overlay_only());
    if (setting == 0 || !scene) {
        if (lights_set) {
            RT64::setGlowLights({});
            lights_set = false;
        }
        return;
    }

    struct Found {
        RT64::GlowLight light;
        float distance;
    };
    static std::vector<Found> found;
    static int blast_frames[kObjectCount] = {};
    found.clear();
    const float strength = setting == 1 ? 0.55f : 1.0f;
    const float at[3] = { read_float(rdram, kAt), read_float(rdram, kAt + 4), read_float(rdram, kAt + 8) };
    for (int i = 0; i < kObjectCount; i++) {
        const uint32_t object = kObjects + i * kObjectSize;
        const gpr base = (gpr)(int32_t)object;
        const int kind = MEM_H(kObjectState, base) != 0 ? MEM_H(kObjectKind, base) : -1;
        const bool blast = kind == kBlast;
        blast_frames[i] = blast ? blast_frames[i] + 1 : 0;
        if (!blast && !(kind >= kFirstPickup && kind <= kLastPickup)) {
            continue;
        }

        Found f{};
        f.distance = 0.0f;
        for (int axis = 0; axis < 3; axis++) {
            f.light.position[axis] = read_float(rdram, object + axis * 4);
            f.distance += (f.light.position[axis] - at[axis]) * (f.light.position[axis] - at[axis]);
        }
        if (!std::isfinite(f.distance)) {
            continue;
        }

        Color color;
        float power;
        if (blast) {
            // Bright at once, then dimmer over about a second (30 frames).
            const float scale = std::clamp(read_float(rdram, object + kObjectScale), 0.5f, 2.0f);
            color = { 1.0f, 0.62f, 0.28f };
            power = blast_frames[i] < 4 ? 0.0f : 2.2f * std::max(1.0f - (float)blast_frames[i] / 34.0f, 0.0f); // it takes a few frames to show
            f.light.radius = 420.0f * scale / 0.6f;
            f.distance = -1.0f; // before any pickup
        }
        else {
            color = pickup_color(kind);
            power = 0.4f;
            f.light.radius = 130.0f;
            f.light.position[1] += 30.0f;
        }
        power *= strength;
        if (power <= 0.0f) {
            continue;
        }
        f.light.color[0] = color.r * power;
        f.light.color[1] = color.g * power;
        f.light.color[2] = color.b * power;
        found.push_back(f);
    }
    std::stable_sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.distance < b.distance; });
    std::vector<RT64::GlowLight> lights;
    for (const Found& f : found) {
        lights.push_back(f.light);
    }
    RT64::setGlowLights(lights);
    lights_set = true;
}
