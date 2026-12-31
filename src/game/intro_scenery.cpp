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
//
// No hook of its own: bmh_frame_built (overlay_loader.cpp) calls it with each
// frame's finished display list, and the calls of these models' lists are
// pointed at lists made here once, which call the model's and then draw the
// rest. The models are known by their lists' contents, the same in every
// version. It's the same at any window size.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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

    enum class Fix { SeaSides, WiderDome, MirroredDome, RoomEnd, HubFront, HubDesk };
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
    };

    constexpr float kWider = 3.0f;       // the dome behind the sea's: enough for 32:9
    constexpr int kSeaEdge = 9000;       // how far the sea goes to each side: to that dome
    constexpr float kSeaTexels = 4096.0f / 6000.0f; // the sea's texture coordinates to a unit
    constexpr int kSeaBack = -3000;      // its far edge, inside the dome
    constexpr int kRoomOpen = 860;       // the room's walls end from here on
    constexpr int kRoomLonger = 1500;
    constexpr int kHubWall = 780;        // the hub's side walls, open at z = 0
    constexpr int kHubLonger = 3000;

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

    uint32_t make(uint8_t* rdram, uint32_t list, uint32_t list_command, const Model& model, const uint32_t (&segments)[16]) {
        const std::vector<Triangle> all = triangles(rdram, list, model.commands, segments);
        if (all.empty()) {
            return 0;
        }
        // The hub's outside, to the left and right of its open front.
        auto facing_out = [](const Triangle& t) {
            return t.v[0].z == 0 && t.v[1].z == 0 && t.v[2].z == 0;
        };
        auto shared = [&](const Triangle& of, const Vertex& a, const Vertex& b) {
            for (const Triangle& t : all) {
                if (model.fix == Fix::HubFront && facing_out(t)) {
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
        // Then its list again for the textures, with the new triangles in place of its own.
        size_t next = 0;
        for (uint32_t i = 0; i < model.commands; i++) {
            const uint32_t w0 = word(rdram, list + i * 8);
            const uint32_t op = w0 >> 24;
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
                else if (model.fix != Fix::HubFront || !facing_out(t)) {
                    for (int k = 0; k < 3; k++) {
                        const Vertex& a = t.v[k];
                        const Vertex& b = t.v[(k + 1) % 3];
                        if (!a.same_place(b) && !shared(t, a, b)) {
                            draw_out(out, model.fix, a, b, t.v[(k + 2) % 3]);
                        }
                    }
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
