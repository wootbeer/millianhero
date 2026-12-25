// Each player's color (Co-op tab: Player 1 Color, Player 2 Color).
//
// The Bomberman model's parts are 4-bit textures with 16-color palettes. The
// player's draw (func_80087C58) sets the model's segments, then calls each
// part's display list, which loads its palette from one of them (a
// G_SETTIMG RGBA16 then G_LOADTLUT). In the first stage (USA): the suit's
// white and greys and the face's skin in one, the belt in one, the gloves,
// boots and antenna's pinks in two.
//
// After a player's draw, recolor() looks through what it added to the
// display list: the segments it set, and the palettes its parts load. Each
// segment holding a palette gets a copy, put in the display list behind a
// branch over it, with the suit's whites and greys tinted to the player's
// color and the pinks turned to its accent hue; the segment command then
// points at the copy. The model's own data is never changed, so each player
// draws in their own colors. Skin, the belt and everything else stay.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "bmh_config.h"
#include "bmh_player_colors.h"

namespace {
    struct Color {
        const char* name;
        uint8_t r, g, b;  // the suit, for white
        int accent_hue;   // the pinks' hue, or -1 to keep them
    };

    // White is the game's own.
    const Color kColors[] = {
        { "White",  255, 255, 255, -1 },
        { "Black",   72,  72,  84, 0 },
        { "Red",    240,  64,  56, 45 },
        { "Blue",    72, 120, 255, 190 },
        { "Green",   80, 200,  88, 55 },
        { "Yellow", 255, 224,  64, 15 },
        { "Aqua",    72, 220, 230, 280 },
        { "Purple", 168,  96, 232, 320 },
        { "Orange", 255, 150,  48, 210 },
        { "Pink",   255, 150, 200, 330 },
        { "Custom",   0,   0,   0, 0 },
    };
    constexpr size_t kCustom = sizeof(kColors) / sizeof(kColors[0]) - 1;

    constexpr uint32_t kDisplayListHead = 0x8016E0FC; // gMasterDisplayList, every version

    uint32_t read32(uint8_t* rdram, uint32_t addr) { return *(uint32_t*)&rdram[(addr & 0x7FFFFF)]; }
    void write32(uint8_t* rdram, uint32_t addr, uint32_t v) { *(uint32_t*)&rdram[(addr & 0x7FFFFF)] = v; }
    uint16_t read16(uint8_t* rdram, uint32_t addr) { return *(uint16_t*)&rdram[(addr & 0x7FFFFF) ^ 2]; }
    void write16(uint8_t* rdram, uint32_t addr, uint16_t v) { *(uint16_t*)&rdram[(addr & 0x7FFFFF) ^ 2] = v; }

    bool in_rdram(uint32_t addr) {
        return addr >= 0x80000000u && addr < 0x80800000u;
    }

    void to_hsv(float r, float g, float b, float& h, float& s, float& v) {
        const float mx = std::max({ r, g, b }), mn = std::min({ r, g, b }), d = mx - mn;
        v = mx;
        s = mx > 0.0f ? d / mx : 0.0f;
        if (d <= 0.0f) {
            h = 0.0f;
        }
        else if (mx == r) {
            h = 60.0f * std::fmod((g - b) / d + 6.0f, 6.0f);
        }
        else if (mx == g) {
            h = 60.0f * ((b - r) / d + 2.0f);
        }
        else {
            h = 60.0f * ((r - g) / d + 4.0f);
        }
    }

    void from_hsv(float h, float s, float v, float& r, float& g, float& b) {
        const float c = v * s, x = c * (1.0f - std::fabs(std::fmod(h / 60.0f, 2.0f) - 1.0f)), m = v - c;
        float r1 = 0, g1 = 0, b1 = 0;
        switch ((int)(h / 60.0f) % 6) {
            case 0: r1 = c; g1 = x; break;
            case 1: r1 = x; g1 = c; break;
            case 2: g1 = c; b1 = x; break;
            case 3: g1 = x; b1 = c; break;
            case 4: r1 = x; b1 = c; break;
            default: r1 = c; b1 = x; break;
        }
        r = r1 + m;
        g = g1 + m;
        b = b1 + m;
    }

    // One palette color (RGBA 5551) in a player's color.
    uint16_t recolor_one(uint16_t c, const Color& to) {
        float r = ((c >> 11) & 31) / 31.0f, g = ((c >> 6) & 31) / 31.0f, b = ((c >> 1) & 31) / 31.0f;
        float h, s, v;
        to_hsv(r, g, b, h, s, v);
        if (s < 0.1f && v > 0.25f) {
            // The suit's white and greys: the color, as bright as they were.
            r = to.r / 255.0f * v;
            g = to.g / 255.0f * v;
            b = to.b / 255.0f * v;
        }
        else if (to.accent_hue >= 0 && s >= 0.25f && (h >= 270.0f || h < 15.0f)) {
            // The pinks: the accent hue.
            from_hsv((float)to.accent_hue, s, v, r, g, b);
        }
        else {
            return c;
        }
        auto five = [](float f) { return (uint16_t)std::clamp((int)std::lround(f * 31.0f), 0, 31); };
        return (uint16_t)((five(r) << 11) | (five(g) << 6) | (five(b) << 1) | (c & 1));
    }

    Color player_color(int player) {
        uint32_t i = bmh::config::get_player_color(player);
        if (i > kCustom) {
            i = 0;
        }
        if (i != kCustom) {
            return kColors[i];
        }
        // Custom: a bright suit of the hue, with the accent opposite it.
        const int hue = bmh::config::get_player_hue(player);
        float r, g, b;
        from_hsv((float)(hue % 360), 0.7f, 1.0f, r, g, b);
        return { "Custom", (uint8_t)(r * 255), (uint8_t)(g * 255), (uint8_t)(b * 255), (hue + 180) % 360 };
    }

    // A palette a part loads: where in which segment, and how many colors.
    struct Palette {
        uint32_t segment, offset, count;
    };

    // The palettes a part's display list loads.
    void find_palettes(uint8_t* rdram, uint32_t dl, std::vector<Palette>& out) {
        uint32_t timg = 0;
        for (int n = 0; n < 512 && in_rdram(dl); n++, dl += 8) {
            const uint32_t w0 = read32(rdram, dl), w1 = read32(rdram, dl + 4);
            const uint8_t op = w0 >> 24;
            if (op == 0xB8) {
                return; // G_ENDDL
            }
            if (op == 0xFD) {
                timg = ((w0 >> 19) & 3) == 2 ? w1 : 0; // a 16-bit image: maybe a palette
            }
            else if (op == 0xF0 && timg != 0) {
                // G_LOADTLUT: the last color's index in lrs, 10.2 fixed point.
                const uint32_t count = ((w1 >> 14) & 0x3FF) + 1;
                const uint32_t segment = (timg >> 24) & 0xF;
                if (segment != 0 && count <= 256) {
                    out.push_back({ segment, timg & 0xFFFFFF, count });
                }
                timg = 0;
            }
            else if (op == 0x06 && ((w0 >> 16) & 0xFF) != 0) {
                return; // a branch: not followed
            }
        }
    }
}

const std::vector<std::string>& bmh::config::player_color_names() {
    static const std::vector<std::string> names = [] {
        std::vector<std::string> v;
        for (const Color& c : kColors) {
            v.push_back(c.name);
        }
        return v;
    }();
    return names;
}

uint32_t bmh::player_colors::display_list_head(uint8_t* rdram) {
    return read32(rdram, kDisplayListHead);
}

void bmh::player_colors::recolor(uint8_t* rdram, int player, uint32_t start) {
    const Color to = player_color(player);
    if (to.accent_hue < 0 && to.r == 255 && to.g == 255 && to.b == 255) {
        return; // the game's own
    }
    const uint32_t end = display_list_head(rdram);
    if (!in_rdram(start) || !in_rdram(end) || end <= start || end - start > 0x10000) {
        return;
    }

    // The segments the draw set (G_MOVEWORD G_MW_SEGMENT), and the parts it calls.
    std::map<uint32_t, uint32_t> segment_cmd; // segment: its command's address
    std::set<uint32_t> parts;
    for (uint32_t a = start; a < end; a += 8) {
        const uint32_t w0 = read32(rdram, a), w1 = read32(rdram, a + 4);
        const uint8_t op = w0 >> 24;
        if (op == 0xBC && (w0 & 0xFF) == 6) {
            segment_cmd[((w0 >> 8) & 0xFFFF) / 4 & 0xF] = a;
        }
        else if (op == 0x06 && in_rdram(w1)) {
            parts.insert(w1);
        }
    }
    std::vector<Palette> found;
    for (uint32_t part : parts) {
        find_palettes(rdram, part, found);
    }
    // Several parts share a palette: each once.
    std::vector<Palette> palettes;
    std::set<std::pair<uint32_t, uint32_t>> seen;
    for (const Palette& p : found) {
        if (seen.insert({ p.segment, p.offset }).second) {
            palettes.push_back(p);
        }
    }

    // Each segment with palettes: how much of it to copy.
    std::map<uint32_t, uint32_t> copy_size;
    for (const Palette& p : palettes) {
        if (segment_cmd.count(p.segment) != 0) {
            uint32_t& size = copy_size[p.segment];
            size = std::max(size, p.offset + p.count * 2);
        }
    }
    uint32_t total = 0;
    for (auto& [segment, size] : copy_size) {
        size = (size + 7) & ~7u;
        if (size > 0x800) {
            size = 0;
        }
        total += size;
    }
    if (total == 0) {
        return;
    }

    // The copies, in the display list behind a branch over them.
    uint32_t head = end;
    const uint32_t data = head + 8;
    write32(rdram, head, 0x06010000); // G_DL, no push: a branch
    write32(rdram, head + 4, data + total);
    uint32_t at = data;
    for (const auto& [segment, size] : copy_size) {
        if (size == 0) {
            continue;
        }
        const uint32_t cmd = segment_cmd[segment];
        const uint32_t base = (read32(rdram, cmd + 4) & 0x1FFFFFFF) | 0x80000000;
        for (uint32_t i = 0; i < size; i += 4) {
            write32(rdram, at + i, read32(rdram, base + i));
        }
        for (const Palette& p : palettes) {
            if (p.segment != segment) {
                continue;
            }
            for (uint32_t i = 0; i < p.count; i++) {
                const uint32_t c = at + p.offset + i * 2;
                write16(rdram, c, recolor_one(read16(rdram, c), to));
            }
        }
        write32(rdram, cmd + 4, at & 0x1FFFFFFF);
        at += size;
    }
    write32(rdram, kDisplayListHead, at);
}
