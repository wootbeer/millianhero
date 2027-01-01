// The scenery of the intro and other scenes in widescreen. Their sets are models made for a 4:3 view
// and end just outside it: the sea was cut along the view's edges, the sky
// behind Bomberman's fall is a quarter of a dome, and the control room has no
// wall behind the camera. Past them the picture was black.
//
// They go on here, with the model's own textures:
// - The sea: every edge along its two sides is drawn out sideways. The dome
//   around it is drawn a second time, wider, behind the first.
// - The quarter dome: its mirror image is drawn beside it.
// - The control room: walls, floor, ceiling and desks go on past the open end.
// - Bomber Base's hub, in the scene after Area 1: it has no front, so its side
//   walls and floor go on there. Its desk was cut off at the picture's bottom
//   edge, too near the camera, where a TV didn't show it: it no longer is.
// - The canyon of Area 2's boss, where Pibot is met: its cliffs go on up, and
//   another one stands past the far end of the rocks behind Bomberman.
// - The elevator: its walls go on past its open front, in front of the black
//   mask around that. Where its windows end, a solid wall goes on.
// - The shaft Nitros waits in near the end: its left wall goes on.
//
// No hook of its own: bmh_frame_built (overlay_loader.cpp) calls it with each
// frame's finished display list, and the calls of these models' lists are
// pointed at lists made here once, which call the model's and then draw the
// rest. The models are known by their lists' contents, the same in every
// version for most. It's the same at any window size.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <vector>

#include "recomp.h"
#include "bmh_intro_scenery.h"

namespace {
    constexpr uint32_t kDisplayListHead = 0x8016E0FC; // gMasterDisplayList, every version
    constexpr uint32_t kPictureBuffer = 0x8016E104;   // what the frame is written to
    constexpr uint32_t kListOffset = 0x80E0;          // its display list in there, every version
    // Past the game's 8 MB (and the runtime's own few bytes after that), but
    // where the N64's 24-bit addresses still reach.
    constexpr uint32_t kMemory = 0x80C00000;
    constexpr uint32_t kMemoryEnd = 0x80D00000;

    enum class Fix { SeaSides, WiderDome, MirroredDome, RoomEnd, HubFront, HubDesk, Cliffs, LastCliffs, Elevator, Shaft };
    struct Model {
        uint32_t commands; // in its list, the end included
        uint64_t hash;     // FNV-1a over their words, addresses counted from the list
        Fix fix;
    };
    constexpr Model kSets[] = {
        { 339, 0x169659D97E9F8D35ull, Fix::SeaSides },
        { 61, 0x18D9F83895106573ull, Fix::WiderDome },
        { 42, 0xB6ED9B49E993FD2Aull, Fix::MirroredDome },
        { 298, 0x6580156D6C6C33A1ull, Fix::RoomEnd }, // two files, for two shots
        { 298, 0xEDAB5A282C298F11ull, Fix::RoomEnd },
        { 179, 0x7C4CD3E50F8F961Cull, Fix::HubFront },
        { 59, 0x89C016BE142AF579ull, Fix::HubFront },
        { 179, 0xFF65C03DE402D77Eull, Fix::HubFront },
        { 59, 0x4D44D90EC7E53E65ull, Fix::HubFront },
        { 403, 0x22160D9F8D4EC1E3ull, Fix::HubDesk },
        // The canyon's upper blocks, from one end to the other.
        { 88, 0x5147DFE2010CA682ull, Fix::Cliffs },
        { 70, 0xFE98C0B95E6FE135ull, Fix::Cliffs },
        { 40, 0x5C0306377B5A2531ull, Fix::Cliffs },
        { 89, 0xEC2D28F55DCDEA3Cull, Fix::Cliffs },
        { 56, 0x782B6A699CB7017Aull, Fix::Cliffs },
        { 111, 0x9CFC6CB0A3059D63ull, Fix::Cliffs },
        { 94, 0x3A17A7973E2886B1ull, Fix::Cliffs },
        { 114, 0x16EA2DDEFBDC1D1Full, Fix::Cliffs },
        { 104, 0xF68CDF6CA529213Aull, Fix::Cliffs },
        { 127, 0xD54BEB681C5A3C36ull, Fix::Cliffs },
        { 67, 0xA18B4297C678823Full, Fix::Cliffs },
        { 89, 0x97AAA5EEACD87D83ull, Fix::Cliffs },
        { 57, 0xE3CC1F6586254659ull, Fix::LastCliffs },
        // And Japan's, whose lists are others.
        { 88, 0x63E7173ECBAE2482ull, Fix::Cliffs },
        { 70, 0x9F07139FF6AAFAF5ull, Fix::Cliffs },
        { 40, 0x0863A1D42CAA93F1ull, Fix::Cliffs },
        { 89, 0xCC28752191AD723Cull, Fix::Cliffs },
        { 56, 0x2D61698BBE21887Aull, Fix::Cliffs },
        { 111, 0x873FC74EA076472Bull, Fix::Cliffs },
        { 94, 0x6B42FA9CCFD700B9ull, Fix::Cliffs },
        { 114, 0xEB3DA3846FE99907ull, Fix::Cliffs },
        { 104, 0xDDC06C21FB404B2Aull, Fix::Cliffs },
        { 127, 0x11F55D691F3F3436ull, Fix::Cliffs },
        { 67, 0x933C9064C8659077ull, Fix::Cliffs },
        { 57, 0x79264817ECB3AF19ull, Fix::LastCliffs },
        { 68, 0x8AD491998A6CB7DBull, Fix::Cliffs },
        { 132, 0x78486F1C95540220ull, Fix::Elevator },
        { 233, 0xBB70E8700E151058ull, Fix::Shaft },
        { 289, 0x0D0372F3D138B817ull, Fix::Shaft }, // Japan's
    };

    constexpr float kWider = 3.0f;       // the dome behind the sea's: enough for 32:9
    constexpr int kSeaEdge = 9000;       // how far the sea goes to each side: to that dome
    constexpr float kSeaTexels = 4096.0f / 6000.0f; // the sea's texture coordinates to a unit
    constexpr int kSeaBack = -3000;      // its far edge, inside the dome
    constexpr int kRoomOpen = 860;       // the room's walls end from here on
    constexpr int kRoomLonger = 1500;
    constexpr int kHubWall = 780;        // the hub's side walls, open at z = 0
    constexpr int kHubLonger = 3000;
    constexpr int kElevatorWall = 200;   // its side walls, open at z = 0
    constexpr int kElevatorWindow = 150; // where its windows are, and how far down they go
    constexpr int kElevatorSill = 60;
    constexpr int kElevatorLonger = 400;
    constexpr int kShaftWall = -720;     // its left wall, which ends at z = 120
    constexpr int kShaftEnd = 120;
    constexpr int kShaftLonger = 2000;
    constexpr int kCliffTop = 2160;      // the canyon's cliffs end from here on up
    constexpr int kCliffHigher = 4300;   // and now here
    constexpr float kCliffTexels = 32.0f / 15.0f; // their texture coordinates to a unit
    // The cliff past their end, from behind the last rocks round to the side (x, z): enough for 32:9.
    constexpr int kCliffPast[][2] = { { 16600, 0 }, { 16300, 2400 }, { 14800, 4600 }, { 12000, 5600 }, { 9000, 5800 } };

    struct Vertex {
        int x, y, z, s, t;
        uint32_t normal;
        bool same_place(const Vertex& v) const { return x == v.x && y == v.y && z == v.z; }
    };
    struct Triangle {
        Vertex v[3];
        uint32_t command; // the one it's drawn by, from the list's start
    };

    uint32_t memory_used = 0;
    std::map<std::pair<uint64_t, uint32_t>, uint32_t> made; // by hash and list: the one made (0: it couldn't be)

    gpr kseg0(uint32_t address) {
        return (gpr)(int32_t)address;
    }

    uint32_t word(uint8_t* rdram, uint32_t address) {
        return (uint32_t)MEM_W(0, kseg0(address));
    }

    Vertex read_vertex(uint8_t* rdram, uint32_t at) {
        const gpr a = kseg0(at);
        return { MEM_H(0, a), MEM_H(2, a), MEM_H(4, a), MEM_H(8, a), MEM_H(10, a), (uint32_t)MEM_W(12, a) };
    }

    // The model's triangles; none if there's anything in its list this doesn't know.
    std::vector<Triangle> triangles(uint8_t* rdram, uint32_t list, uint32_t commands, const uint32_t (&segments)[16]) {
        std::vector<Triangle> out;
        Vertex loaded[32] = {};
        for (uint32_t i = 0; i < commands; i++) {
            const uint32_t w0 = word(rdram, list + i * 8);
            const uint32_t w1 = word(rdram, list + i * 8 + 4);
            const uint32_t op = w0 >> 24;
            if (op == 0x06) {
                return {};
            }
            if (op == 0x04) { // F3DEX's G_VTX
                const uint32_t first = ((w0 >> 16) & 0xFF) / 2;
                const uint32_t count = (w0 >> 10) & 0x3F;
                const uint32_t from = segments[(w1 >> 24) & 0xF] + (w1 & 0xFFFFFF);
                if (first + count > 32 || from + count * 16 > 0x800000) {
                    return {};
                }
                for (uint32_t v = 0; v < count; v++) {
                    loaded[first + v] = read_vertex(rdram, 0x80000000u + from + v * 16);
                }
            }
            for (int half = 0; half < 2; half++) { // G_TRI2 has one in each word, G_TRI1 in the second
                if (op == 0xB1 || (op == 0xBF && half == 1)) {
                    const uint32_t w = half == 0 ? w0 : w1;
                    Triangle t;
                    for (int k = 0; k < 3; k++) {
                        t.v[k] = loaded[((w >> (16 - k * 8)) & 0xFF) / 2 % 32];
                    }
                    t.command = i;
                    out.push_back(t);
                }
            }
        }
        return out;
    }

    class Writer {
    public:
        explicit Writer(uint8_t* rdram) : rdram(rdram) {}
        void cmd(uint32_t w0, uint32_t w1) {
            commands.push_back(w0);
            commands.push_back(w1);
        }
        void polygon(const std::vector<Vertex>& corners) { // 3 or 4
            const uint32_t count = (uint32_t)corners.size();
            loads.push_back({ commands.size() + 1, vertices.size() });
            cmd(0x04000000 | (count << 10) | (count * 16 - 1), 0);
            vertices.insert(vertices.end(), corners.begin(), corners.end());
            cmd(0xBF000000, 0x00000204);
            if (count == 4) {
                cmd(0xBF000000, 0x00000406);
            }
        }
        // To the game's memory: the list's address, or 0 if there's no room.
        uint32_t finish() {
            const uint32_t vertices_at = kMemory + memory_used;
            const uint32_t list_at = vertices_at + (uint32_t)vertices.size() * 16;
            const uint32_t end = list_at + (uint32_t)commands.size() * 4;
            if (end > kMemoryEnd) {
                return 0;
            }
            memory_used = end - kMemory;
            for (size_t i = 0; i < vertices.size(); i++) {
                const Vertex& v = vertices[i];
                const gpr a = kseg0(vertices_at + (uint32_t)i * 16);
                MEM_H(0, a) = (int16_t)v.x;
                MEM_H(2, a) = (int16_t)v.y;
                MEM_H(4, a) = (int16_t)v.z;
                MEM_H(6, a) = 0;
                MEM_H(8, a) = (int16_t)v.s;
                MEM_H(10, a) = (int16_t)v.t;
                MEM_W(12, a) = (int32_t)v.normal;
            }
            for (const Load& load : loads) {
                commands[load.command] = (vertices_at & 0xFFFFFF) + (uint32_t)load.vertex * 16;
            }
            for (size_t i = 0; i < commands.size(); i++) {
                MEM_W(0, kseg0(list_at + (uint32_t)i * 4)) = (int32_t)commands[i];
            }
            return list_at;
        }

    private:
        struct Load { size_t command, vertex; };
        uint8_t* rdram;
        std::vector<uint32_t> commands;
        std::vector<Vertex> vertices;
        std::vector<Load> loads;
    };

    // How the texture goes on from the triangle's a and b by `z` along the room.
    void room_texture(const Vertex& a, const Vertex& b, const Vertex& c, float z, float& s, float& t) {
        // z in terms of the triangle's sides, by least squares.
        const float u[3] = { (float)(b.x - a.x), (float)(b.y - a.y), (float)(b.z - a.z) };
        const float v[3] = { (float)(c.x - a.x), (float)(c.y - a.y), (float)(c.z - a.z) };
        const float uu = u[0] * u[0] + u[1] * u[1] + u[2] * u[2];
        const float vv = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
        const float uv = u[0] * v[0] + u[1] * v[1] + u[2] * v[2];
        const float determinant = uu * vv - uv * uv;
        s = t = 0.0f;
        if (determinant > 1.0f) {
            const float along_u = (u[2] * z * vv - v[2] * z * uv) / determinant;
            const float along_v = (v[2] * z * uu - u[2] * z * uv) / determinant;
            s = along_u * (float)(b.s - a.s) + along_v * (float)(c.s - a.s);
            t = along_u * (float)(b.t - a.t) + along_v * (float)(c.t - a.t);
        }
    }

    // The wall from a window's end on, from the corner above that, in the texture of the wall there.
    void window_end(Writer& out, const Vertex& corner, int longer, float s, float t) {
        Vertex top = corner;
        top.normal = corner.x < 0 ? 0x7F0000FF : 0x810000FF; // into the elevator
        Vertex bottom = top;
        bottom.y = kElevatorSill;
        bottom.s += (top.y - bottom.y) * 8; // about that wall's own scale
        Vertex far_top = top, far_bottom = bottom;
        for (Vertex* v : { &far_top, &far_bottom }) {
            v->s += (int)std::lround(s);
            v->t += (int)std::lround(t);
            v->z += longer;
        }
        if (corner.x < 0) {
            out.polygon({ bottom, top, far_top, far_bottom });
        }
        else {
            out.polygon({ top, bottom, far_bottom, far_top });
        }
    }

    // What to add at triangle `t`'s side from a to b, which no other triangle has.
    void draw_out(Writer& out, Fix fix, const Vertex& a, const Vertex& b, const Vertex& c) {
        Vertex far_a = a, far_b = b;
        if (fix == Fix::SeaSides) {
            if (a.z == kSeaBack && b.z == kSeaBack) {
                return;
            }
            const int edge = a.x + b.x < 0 ? -kSeaEdge : kSeaEdge;
            for (Vertex* v : { &far_a, &far_b }) {
                v->s += (int)std::lround((float)(edge - v->x) * kSeaTexels);
                v->x = edge;
            }
        }
        else if (fix == Fix::HubFront) {
            if (a.z != 0 || b.z != 0 || std::abs(a.x) > kHubWall || std::abs(b.x) > kHubWall) {
                return;
            }
            float s, t;
            room_texture(a, b, c, (float)kHubLonger, s, t);
            for (Vertex* v : { &far_a, &far_b }) {
                v->s += (int)std::lround(s);
                v->t += (int)std::lround(t);
                v->z += kHubLonger;
            }
        }
        else if (fix == Fix::Elevator || fix == Fix::Shaft) {
            const bool elevator = fix == Fix::Elevator;
            const int end = elevator ? 0 : kShaftEnd;
            if (a.z != end || b.z != end ||
                (elevator ? std::abs(a.x) > kElevatorWall || std::abs(b.x) > kElevatorWall : a.x != kShaftWall || b.x != kShaftWall)) {
                return;
            }
            const int longer = elevator ? kElevatorLonger : kShaftLonger;
            float s, t;
            room_texture(a, b, c, (float)longer, s, t);
            for (Vertex* v : { &far_a, &far_b }) {
                v->s += (int)std::lround(s);
                v->t += (int)std::lround(t);
                v->z += longer;
            }
            for (const Vertex* v : { &a, &b }) {
                if (elevator && std::abs(v->x) == kElevatorWindow && v->y > kElevatorSill) {
                    window_end(out, *v, longer, s, t);
                }
            }
        }
        else if (fix == Fix::Cliffs || fix == Fix::LastCliffs) {
            if (a.y < kCliffTop || b.y < kCliffTop) {
                return;
            }
            for (Vertex* v : { &far_a, &far_b }) {
                v->t += (int)std::lround((float)(kCliffHigher - v->y) * kCliffTexels);
                v->y = kCliffHigher;
            }
        }
        else {
            const bool plain = a.s == b.s && a.s == c.s && a.t == b.t && a.t == c.t; // the posts' ends
            if (a.z < kRoomOpen || b.z < kRoomOpen || plain) {
                return;
            }
            float s, t;
            room_texture(a, b, c, (float)kRoomLonger, s, t);
            for (Vertex* v : { &far_a, &far_b }) {
                v->s += (int)std::lround(s);
                v->t += (int)std::lround(t);
                v->z += kRoomLonger;
            }
        }
        out.polygon({ b, a, far_a, far_b });
    }

    void cliff_past(Writer& out) {
        // As the rocks beside it are lit: facing the canyon.
        constexpr uint32_t kNormal = 0xB4265EFF;
        float along = 0.0f;
        for (size_t i = 0; i + 1 < std::size(kCliffPast); i++) {
            const int* from = kCliffPast[i];
            const int* to = kCliffPast[i + 1];
            const float end = along + std::hypot((float)(to[0] - from[0]), (float)(to[1] - from[1]));
            auto corner = [](const int* at, int y, float s) {
                return Vertex{ at[0], y, at[1], (int)std::lround(s * kCliffTexels), (int)std::lround((float)y * kCliffTexels), kNormal };
            };
            out.polygon({ corner(from, 0, along), corner(to, 0, end), corner(to, kCliffHigher, end), corner(from, kCliffHigher, along) });
            along = end;
        }
    }

    uint32_t make(uint8_t* rdram, uint32_t list, uint32_t list_command, const Model& model, const uint32_t (&segments)[16]) {
        const std::vector<Triangle> all = triangles(rdram, list, model.commands, segments);
        if (all.empty()) {
            return 0;
        }
        // What's outside, to the left and right of the hub's or elevator's open front, or beside the shaft's wall.
        const bool has_outside = model.fix == Fix::HubFront || model.fix == Fix::Elevator || model.fix == Fix::Shaft;
        auto facing_out = [&](const Triangle& t) {
            const int z = model.fix == Fix::Shaft ? kShaftEnd : 0;
            return has_outside && t.v[0].z == z && t.v[1].z == z && t.v[2].z == z;
        };
        auto shared = [&](const Triangle& of, const Vertex& a, const Vertex& b) {
            for (const Triangle& t : all) {
                if (facing_out(t)) {
                    continue;
                }
                for (int k = 0; k < 3 && &t != &of; k++) {
                    const Vertex& c = t.v[k];
                    const Vertex& d = t.v[(k + 1) % 3];
                    if ((c.same_place(a) && d.same_place(b)) || (c.same_place(b) && d.same_place(a))) {
                        return true;
                    }
                }
            }
            return false;
        };

        Writer out(rdram);
        if (model.fix == Fix::HubDesk) {
            out.cmd(0x6400002F, 0); // gEXSetNearClipping: off
            out.cmd(0x06000000, list_command);
            out.cmd(0x6400002F, 1);
            out.cmd(0xB8000000, 0);
            return out.finish();
        }
        out.cmd(0x06000000, list_command); // the model as it is
        const bool beside_camera = model.fix == Fix::Elevator; // its walls go on past the camera
        if (beside_camera) {
            out.cmd(0x6400002F, 0); // gEXSetNearClipping: off
        }
        // Then its list again for the textures, with the new triangles in place of its own.
        size_t next = 0;
        for (uint32_t i = 0; i < model.commands; i++) {
            const uint32_t w0 = word(rdram, list + i * 8);
            const uint32_t op = w0 >> 24;
            if (op == 0xB8 && beside_camera) {
                out.cmd(0x6400002F, 1);
            }
            if (op != 0x04 && op != 0xB1 && op != 0xBF) {
                out.cmd(w0, word(rdram, list + i * 8 + 4));
            }
            for (; next < all.size() && all[next].command == i; next++) {
                const Triangle& t = all[next];
                if (model.fix == Fix::WiderDome) {
                    std::vector<Vertex> corners(t.v, t.v + 3);
                    for (Vertex& v : corners) {
                        v.x = (int)std::lround((float)v.x * kWider);
                    }
                    out.polygon(corners);
                }
                else if (model.fix == Fix::MirroredDome) {
                    std::vector<Vertex> corners = { t.v[1], t.v[0], t.v[2] };
                    for (Vertex& v : corners) {
                        v.x = -v.x;
                        const int8_t normal = (int8_t)(v.normal >> 24);
                        v.normal = (v.normal & 0xFFFFFF) | ((uint32_t)(uint8_t)(normal == -128 ? 127 : -normal) << 24);
                    }
                    out.polygon(corners);
                }
                else if (!facing_out(t)) {
                    for (int k = 0; k < 3; k++) {
                        const Vertex& a = t.v[k];
                        const Vertex& b = t.v[(k + 1) % 3];
                        if (!a.same_place(b) && !shared(t, a, b)) {
                            draw_out(out, model.fix, a, b, t.v[(k + 2) % 3]);
                        }
                    }
                }
                if (model.fix == Fix::LastCliffs && next + 1 == all.size()) {
                    cliff_past(out); // with the last triangle's texture, the cliffs'
                }
            }
        }
        return out.finish();
    }

    // The model this list draws, if it's one of the intro's.
    const Model* find(uint8_t* rdram, uint32_t list) {
        for (const Model& model : kSets) {
            // Its end where it should be? Few other lists get past this.
            const uint32_t last = list + (model.commands - 1) * 8;
            if (last + 8 > 0x80800000u || word(rdram, last) != 0xB8000000u) {
                continue;
            }
            uint64_t hash = 0xCBF29CE484222325ull;
            for (uint32_t i = 0; i < model.commands * 2; i++) {
                uint32_t value = word(rdram, list + i * 4);
                if ((i & 1) != 0 && value >= 0x80000000u && value < 0x80800000u) {
                    value -= list; // a stage's data can be somewhere else in another version
                }
                hash = (hash ^ value) * 0x100000001B3ull;
            }
            if (hash == model.hash) {
                return &model;
            }
        }
        return nullptr;
    }
}

void bmh::widen_intro_scenery(uint8_t* rdram) {
    const uint32_t begin = word(rdram, kPictureBuffer) + kListOffset;
    const uint32_t end = word(rdram, kDisplayListHead);
    if (begin < 0x80000000u || end > 0x80800000u || begin >= end || (begin & 7) != 0) {
        return;
    }
    uint32_t segments[16] = {};
    for (uint32_t at = begin; at < end; at += 8) {
        const uint32_t w0 = word(rdram, at);
        const uint32_t w1 = word(rdram, at + 4);
        if ((w0 & 0xFF0000FFu) == 0xBC000006u) { // gSPSegment
            segments[(w0 >> 10) & 0xF] = w1 & 0x7FFFFF;
        }
        else if (w0 == 0x06000000u) { // gSPDisplayList
            const uint32_t physical = segments[(w1 >> 24) & 0xF] + (w1 & 0xFFFFFF);
            if (physical >= 0x800000 || (physical & 7) != 0) {
                continue;
            }
            const uint32_t list = 0x80000000u + physical;
            const Model* model = find(rdram, list);
            if (model == nullptr) {
                continue;
            }
            auto it = made.find({ model->hash, list });
            if (it == made.end()) {
                it = made.emplace(std::make_pair(model->hash, list), make(rdram, list, w1, *model, segments)).first;
                if (std::getenv("BMH_DEBUG_LOG") != nullptr) {
                    std::fprintf(stderr, "[BMH] scenery %d: list 0x%08X, %u bytes in all\n", (int)model->fix, it->second, memory_used);
                }
            }
            if (it->second != 0) {
                // The model's own address in its segment may be another one next time.
                MEM_W(4, kseg0(it->second)) = (int32_t)w1;
                MEM_W(4, kseg0(at)) = (int32_t)(it->second & 0xFFFFFF);
            }
        }
    }
}
