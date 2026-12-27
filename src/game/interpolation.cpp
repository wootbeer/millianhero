// What RT64 needs to know to draw pictures between two of the game's.
//
// The game multiplies the camera into every object's matrix, so RT64 only saw objects moving in
// front of a camera that never did: turning it moved far scenery hundreds of units at once, too far
// to pair with the picture before (lib-patches/rt64/0011, 0013), and those parts stood still in
// between. The game's own look-at call has the camera, so its inverse goes to RT64 there: scenery
// then stays put in the world and the camera is what moves.
//
// Each object's matrices also get an ID made of the object, its part and its model, so RT64 doesn't
// have to guess which of several alike went where.
//
// Hooks (bmh.*.toml): bmh_camera at the start of guLookAt, bmh_object as the game picks an object's
// part to draw, bmh_object_begin and bmh_object_end around the drawing of its model. Everything
// is written into the picture's own display list and comes from the game's state, the same in netplay's PCs.
#include <cmath>
#include <cstdint>
#include <cstring>

#include "recomp.h"

#include "bmh_recomp_hooks.h"

namespace {
    constexpr uint32_t kDisplayListHead = 0x8016E0FC; // gMasterDisplayList, every version
    constexpr uint32_t kObjects = 0x80154150;         // objects, every version
    constexpr uint32_t kObjectSize = 0x150;
    constexpr uint32_t kObjectCount = 256;
    constexpr uint32_t kObjectKind = 0xE4;            // s16
    constexpr uint32_t kObjectModels = 0x140;         // s16[4]: each part's model, -1 for none
    constexpr uint32_t kModels = 0x80165290;          // every version
    constexpr uint32_t kModelSize = 0x70;
    constexpr uint32_t kModelCount = 256;
    constexpr uint32_t kModelTime = 0x24;             // f32: where its animation is

    // Kinds whose animation starts over with a jump: a bomb's explosion, the arrows at the goal.
    constexpr int kExplosion = 0x06;
    constexpr int kGoalArrows = 0x40;

    constexpr uint32_t kCameraId = 0x424D0001;
    constexpr uint32_t kObjectId = 0x43000000;
    constexpr uint32_t kPlayer2Id = 0x44000000;

    // More than this in one update of the game is a cut to another place, not a move.
    constexpr double kCutDistance = 400.0;
    constexpr double kCutCosine = 0.866; // 30 degrees

    struct Camera {
        double eye[3];
        double look[3];
        bool valid;
    };
    Camera last_camera{};
    uint32_t object = 0;
    uint32_t part = 0;
    bool player2 = false; // drawing player 2, who is in player 1's objects for that
    float model_times[kModelCount]{};

    gpr kseg0(uint32_t address) {
        return (gpr)(int32_t)address;
    }

    float to_float(uint32_t bits) {
        float f;
        std::memcpy(&f, &bits, 4);
        return f;
    }

    int32_t to_bits(float f) {
        int32_t bits;
        std::memcpy(&bits, &f, 4);
        return bits;
    }

    struct List {
        uint8_t* rdram;
        gpr at; // where the list's end is kept
        gpr head;
        List(uint8_t* rdram, gpr at) : rdram(rdram), at(at), head(kseg0((uint32_t)MEM_W(0, at))) {}
        ~List() { MEM_W(0, at) = (int32_t)(uint32_t)head; }
        void cmd(uint32_t w0, uint32_t w1) {
            MEM_W(0, head) = (int32_t)w0;
            MEM_W(4, head) = (int32_t)w1;
            head += 8;
        }
        void enable() { cmd(0x00525464, 0x10000064); } // gEXEnable (src/game/hud.cpp)
        // gEXMatrixGroup: position to perspective interpolated, or nothing with ID 0; the rest left to RT64.
        void group(uint32_t id, bool push, bool projection, bool decompose) {
            const uint32_t move = (id != 0) ? 1 : 0; // G_EX_COMPONENT_INTERPOLATE or SKIP
            const uint32_t rest = (id != 0) ? 2 : 0; // G_EX_COMPONENT_AUTO or SKIP
            uint32_t flags = (push ? 1 : 0) | (projection ? 2 : 0) | (decompose ? 4 : 0);
            for (int shift = 3; shift <= 11; shift += 2) {
                flags |= move << shift;
            }
            flags |= (rest << 13) | (rest << 15) | (rest << 22) | (rest << 24);
            cmd(0x6400000C, id);
            cmd(flags, 0);
        }
        void pop_group() { cmd(0x6400000D, 1); }
    };

    double dot(const double* a, const double* b) {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    }

    void cross(const double* a, const double* b, double* out) {
        out[0] = a[1] * b[2] - a[2] * b[1];
        out[1] = a[2] * b[0] - a[0] * b[2];
        out[2] = a[0] * b[1] - a[1] * b[0];
    }

    bool normalize(double* v) {
        const double length = std::sqrt(dot(v, v));
        if (!(length > 1e-6) || !std::isfinite(length)) {
            return false;
        }
        for (int i = 0; i < 3; i++) {
            v[i] /= length;
        }
        return true;
    }
}

// guLookAt(matrix, eye, at, up): the eye's x to z in a1 to a3, the others on the stack.
extern "C" void bmh_camera(uint8_t* rdram, void* ctx_ptr) {
    recomp_context* ctx = (recomp_context*)ctx_ptr;
    double eye[3] = { to_float((uint32_t)ctx->r5), to_float((uint32_t)ctx->r6), to_float((uint32_t)ctx->r7) };
    double look[3], up[3];
    for (int i = 0; i < 3; i++) {
        look[i] = eye[i] - to_float((uint32_t)MEM_W(0x10 + i * 4, ctx->r29));
        up[i] = to_float((uint32_t)MEM_W(0x1C + i * 4, ctx->r29));
    }
    double right[3];
    if (!normalize(look)) {
        last_camera.valid = false;
        return;
    }
    cross(up, look, right);
    if (!normalize(right)) {
        last_camera.valid = false;
        return;
    }
    cross(look, right, up);

    Camera camera{};
    camera.valid = true;
    double distance = 0.0;
    for (int i = 0; i < 3; i++) {
        camera.eye[i] = eye[i];
        camera.look[i] = look[i];
        distance += (eye[i] - last_camera.eye[i]) * (eye[i] - last_camera.eye[i]);
    }
    if (!std::isfinite(distance)) {
        last_camera.valid = false;
        return;
    }
    const bool cut = !last_camera.valid || distance > kCutDistance * kCutDistance ||
        dot(look, last_camera.look) < kCutCosine;
    last_camera = camera;

    // The camera's place in the world, the inverse of the matrix the game makes: its axes as rows, then the eye.
    // Right after a branch over it, as the picture is read later than it's made.
    List list(rdram, kseg0(kDisplayListHead));
    list.enable();
    const gpr matrix = list.head + 8;
    list.cmd(0x06010000, (uint32_t)(matrix + 64)); // gSPBranchList
    const double* rows[4] = { right, up, look, eye };
    for (int row = 0; row < 4; row++) {
        for (int i = 0; i < 4; i++) {
            const double v = i < 3 ? rows[row][i] : (row == 3 ? 1.0 : 0.0);
            MEM_W((row * 4 + i) * 4, matrix) = to_bits((float)v);
        }
    }
    list.head = matrix + 64;
    list.cmd(0x6400002E, (uint32_t)matrix); // gEXSetViewMatrixFloat
    list.group(cut ? 0 : kCameraId, false, true, false);
}

extern "C" void bmh_object(uint32_t id, uint32_t which) {
    object = id;
    part = which;
}

// Player 1 and 2 must not share IDs: when one isn't drawn (blinking after a hit, joining), the other's
// parts would be paired with theirs.
extern "C" void bmh_object_player2(bool drawing) {
    player2 = drawing;
}

// `at`: the address of the end of the list being written.
extern "C" void bmh_object_begin(uint8_t* rdram, uint32_t at, uint32_t model) {
    uint32_t id = 0;
    if (object < kObjectCount && part < 4) {
        const uint32_t address = kObjects + object * kObjectSize;
        const int index = MEM_H(kObjectModels + part * 2, kseg0(address));
        bool jumped = false;
        if (index >= 0 && index < (int)kModelCount) {
            const float time = to_float((uint32_t)MEM_W(kModelTime, kseg0(kModels + index * kModelSize)));
            jumped = time < model_times[index];
            model_times[index] = time;
        }
        const int kind = MEM_H(kObjectKind, kseg0(address));
        if (!jumped || (kind != kExplosion && kind != kGoalArrows)) {
            // The model's address is a multiple of 8 in 8 MB: 20 bits, folded to 14.
            const uint32_t bits = (model & 0x7FFFFF) >> 3;
            id = (player2 ? kPlayer2Id : kObjectId) | (object << 16) | (part << 14) | ((bits ^ (bits >> 14)) & 0x3FFF);
        }
    }
    List list(rdram, kseg0(at));
    list.enable();
    list.group(id, true, false, true);
}

extern "C" void bmh_object_end(uint8_t* rdram, uint32_t at) {
    List list(rdram, kseg0(at));
    list.pop_group();
}
