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
// points at the copy. Where a part has more in that segment than the copy
// holds (the Bomber Marine's corners are 8 KB further on), the segment stays
// and the part's list is copied, with its palettes pointed at copies. The
// model's own data is never changed, so each player draws in their own colors. Skin, the belt and everything else stay.
#include <algorithm>
#include <array>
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

    // What a part's list reads from a segment: where in it, and how much.
    struct Read {
        uint32_t segment, offset, size;
        uint32_t palette; // the command setting its address, from the list's start; kNotPalette if it's no palette
    };
    constexpr uint32_t kNotPalette = ~0u;
    struct Part {
        std::vector<Read> reads;
        uint32_t commands = 0; // in its list, the end included; 0 if that wasn't found
    };

    // The commands that set each segment (G_MOVEWORD G_MW_SEGMENT), 0 for one the draw didn't set.
    using Segments = std::array<uint32_t, 16>;

    uint32_t segment_base(uint8_t* rdram, uint32_t command) {
        return (read32(rdram, command + 4) & 0x1FFFFFFF) | 0x80000000;
    }

    // Bomberman's own palettes are the same in every stage: the suit's has the
    // face's light skin, the pinks' have a near-white pink and one of two light
    // ones. His vehicles are drawn with him and have neither: they keep theirs.
    bool is_bombermans(uint8_t* rdram, uint32_t palette, uint32_t count) {
        bool skin = false, lightest = false, light = false;
        for (uint32_t i = 0; i < count; i++) {
            const uint16_t c = read16(rdram, palette + i * 2);
            skin |= c == 0xFEA7;
            lightest |= c == 0xFDFF;
            light |= c == 0xFC3B || c == 0xFCFB;
        }
        return skin || (lightest && light);
    }

    Part read_part(uint8_t* rdram, uint32_t list, const Segments& segments) {
        Part part;
        uint32_t image = 0, image_size = 0, image_command = 0;
        auto add = [&](uint32_t address, uint32_t size, uint32_t palette) {
            const uint32_t segment = (address >> 24) & 0xF;
            if (segment != 0) {
                part.reads.push_back({ segment, address & 0xFFFFFF, size, palette });
            }
        };
        for (uint32_t n = 0; n < 512 && in_rdram(list + n * 8); n++) {
            const uint32_t w0 = read32(rdram, list + n * 8), w1 = read32(rdram, list + n * 8 + 4);
            switch (w0 >> 24) {
                case 0xB8: // G_ENDDL
                    part.commands = n + 1;
                    return part;
                case 0xFD: // G_SETTIMG
                    image = w1;
                    image_size = (w0 >> 19) & 3;
                    image_command = n;
                    break;
                case 0xF0: { // G_LOADTLUT: the last color's index in lrs, 10.2 fixed point
                    const uint32_t count = ((w1 >> 14) & 0x3FF) + 1;
                    const uint32_t command = segments[(image >> 24) & 0xF];
                    const bool ours = image_size == 2 && count <= 256 && command != 0 &&
                        is_bombermans(rdram, segment_base(rdram, command) + (image & 0xFFFFFF), count);
                    add(image, count * 2, ours ? image_command : kNotPalette);
                    break;
                }
                case 0xF3: // G_LOADBLOCK: the last texel's index in lrs
                    add(image, ((((w1 >> 12) & 0xFFF) + 1) << image_size) / 2, kNotPalette);
                    break;
                case 0xF4: // G_LOADTILE: not worked out how much, so more than is ever copied
                    add(image, 0x10000, kNotPalette);
                    break;
                case 0x04: // G_VTX
                    add(w1, ((w0 >> 10) & 0x3F) * 16, kNotPalette);
                    break;
                case 0x01: // G_MTX
                    add(w1, 64, kNotPalette);
                    break;
                case 0x03: // G_MOVEMEM: a light
                    add(w1, 16, kNotPalette);
                    break;
                case 0x06: // G_DL
                    add(w1, 0x10000, kNotPalette);
                    if (((w0 >> 16) & 0xFF) != 0) {
                        return part; // a branch: not followed
                    }
                    break;
                default:
                    break;
            }
        }
        return part;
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

    // The parts it calls. Several calls can share one.
    struct Call {
        uint32_t command, list;
        Segments segments;
        const Part* part;
    };
    std::vector<Call> calls;
    std::map<std::pair<uint32_t, Segments>, Part> parts;
    Segments segments{};
    for (uint32_t a = start; a < end; a += 8) {
        const uint32_t w0 = read32(rdram, a), w1 = read32(rdram, a + 4);
        const uint8_t op = w0 >> 24;
        if (op == 0xBC && (w0 & 0xFF) == 6) {
            segments[((w0 >> 8) & 0xFFFF) / 4 & 0xF] = a;
        }
        else if (op == 0x06 && in_rdram(w1)) {
            auto [it, added] = parts.try_emplace({ w1, segments });
            if (added) {
                it->second = read_part(rdram, w1, segments);
            }
            calls.push_back({ a, w1, segments, &it->second });
        }
    }

    // How much of each segment to copy, by its command: up to the last palette's end.
    std::map<uint32_t, uint32_t> copy_size;
    for (const Call& call : calls) {
        for (const Read& read : call.part->reads) {
            const uint32_t command = call.segments[read.segment];
            if (read.palette != kNotPalette && command != 0) {
                uint32_t& size = copy_size[command];
                size = std::max(size, (read.offset + read.size + 7) & ~7u);
            }
        }
    }
    if (copy_size.empty()) {
        return;
    }
    // None of it where that's a lot, or something else is read past it: its parts' lists are copied.
    for (const Call& call : calls) {
        for (const Read& read : call.part->reads) {
            auto it = copy_size.find(call.segments[read.segment]);
            if (it != copy_size.end() && (it->second > 0x800 || read.offset + read.size > it->second)) {
                it->second = 0;
            }
        }
    }

    // The copies, in the display list behind a branch over them.
    const uint32_t data = end + 8;
    uint32_t at = data;
    auto copy = [&](uint32_t from, uint32_t size) {
        const uint32_t to_address = at;
        for (uint32_t i = 0; i < size; i += 4) {
            write32(rdram, at + i, read32(rdram, from + i));
        }
        at += (size + 7) & ~7u;
        return to_address;
    };
    auto tint = [&](uint32_t address, uint32_t size) {
        for (uint32_t i = 0; i < size; i += 2) {
            write16(rdram, address + i, recolor_one(read16(rdram, address + i), to));
        }
    };
    auto base = [&](uint32_t command) { return segment_base(rdram, command); };

    // First the lists, while the segments still say where the model's own data is.
    std::map<uint32_t, uint32_t> palettes; // the model's: its copy
    std::map<std::pair<uint32_t, Segments>, uint32_t> lists;
    for (const Call& call : calls) {
        const Part& part = *call.part;
        auto& list = lists[{ call.list, call.segments }];
        for (const Read& read : part.reads) {
            const uint32_t command = call.segments[read.segment];
            if (list != 0 || part.commands == 0 || read.palette == kNotPalette || command == 0 || copy_size[command] != 0) {
                continue;
            }
            list = copy(call.list, part.commands * 8);
        }
        if (list == 0) {
            continue;
        }
        for (const Read& read : part.reads) {
            const uint32_t command = call.segments[read.segment];
            if (read.palette == kNotPalette || command == 0 || copy_size[command] != 0) {
                continue;
            }
            uint32_t& palette = palettes[base(command) + read.offset];
            if (palette == 0) {
                palette = copy(base(command) + read.offset, read.size);
                tint(palette, read.size);
            }
            write32(rdram, list + read.palette * 8 + 4, palette & 0x1FFFFFFF);
        }
        write32(rdram, call.command + 4, list);
    }
    // Then the segments.
    for (const auto& [command, size] : copy_size) {
        if (size == 0) {
            continue;
        }
        const uint32_t segment_copy = copy(base(command), size);
        std::set<uint32_t> tinted; // several parts share a palette: each once
        for (const Call& call : calls) {
            for (const Read& read : call.part->reads) {
                if (read.palette != kNotPalette && call.segments[read.segment] == command && tinted.insert(read.offset).second) {
                    tint(segment_copy + read.offset, read.size);
                }
            }
        }
        write32(rdram, command + 4, segment_copy & 0x1FFFFFFF);
    }
    if (at == data) {
        return;
    }
    write32(rdram, end, 0x06010000); // G_DL, no push: a branch
    write32(rdram, end + 4, at);
    write32(rdram, kDisplayListHead, at);
}
