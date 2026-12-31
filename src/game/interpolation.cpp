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
// Some parts jump while the rest of the model goes on: the bubbles in the intro start over from
// Bomberman's mouth, and an explosion's ring is hidden by making it tiny once it's at its largest. In
// between they'd have been seen on their way there, so those parts aren't interpolated (lib-patches/rt64/0050).
//
// Conveyor belts, rivers and waterfalls are a series of pictures, each the one before moved a little.
// RT64 gets the picture before with each, to move the texture in between too (lib-patches/rt64/0043).
//
// Hooks (bmh.*.toml): bmh_camera at the start of guLookAt, bmh_object as the game picks an object's
// part to draw, bmh_object_begin and bmh_object_end around the drawing of its model. Everything
// is written into the picture's own display list and comes from the game's state, the same in netplay's PCs.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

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

    // An object's animated textures. Each has the series' description, and where it is in it.
    constexpr uint32_t kObjectTextures = 0x148;       // s16[4]: -1 for none
    constexpr uint32_t kTextures = 0x8016C298;        // every version
    constexpr uint32_t kTextureCount = 128;
    constexpr uint32_t kFiles = 0x8016CAA0;           // a pointer and a size for each, every version
    constexpr uint32_t kPictureBuffer = 0x8016E104;   // what the picture is written to, another than the last one's

    // Kinds whose animation starts over with a jump: a bomb's explosion, the arrows at the goal.
    constexpr int kExplosion = 0x06;
    constexpr int kGoalArrows = 0x40;

    // A part jumps if it moves this far in one update, and this many times as far as in the one before,
    // or gets this much smaller at once. While the others move much too, it's a limb taking another
    // pose, which must stay together with the rest, unless it was hidden before or the whole model went far.
    constexpr double kPartJump = 60.0;
    constexpr size_t kMostParts = 2;
    constexpr double kOthersMove = 12.0;
    constexpr double kModelJump = 200.0;
    constexpr double kJumpTimes = 8.0;
    constexpr double kLeastMove = 2.0;
    constexpr double kShrink = 0.25;
    constexpr double kHidden = 0.05; // the size

    constexpr uint32_t kCameraId = 0x424D0001;
    constexpr uint32_t kObjectId = 0x43000000;
    constexpr uint32_t kPlayer2Id = 0x44000000;

    // More than this in one update of the game is a cut to another place, not a move.
    constexpr double kCutDistance = 400.0;
    constexpr double kCutCosine = 0.866; // 30 degrees

    struct Camera {
        double eye[3];
        double look[3];
        double right[3];
        double up[3];
        bool valid;
    };
    Camera last_camera{};
    uint32_t object = 0;
    uint32_t part = 0;
    bool player2 = false; // drawing player 2, who is in player 1's objects for that
    float model_times[kModelCount]{};

    // Where the parts of an object's model were in the last picture sent.
    struct Part {
        double place[3];
        double size;
        double moved;
        double shrunk; // its size, by the size it had before
        uint32_t address;
    };
    struct ModelState {
        uint32_t model = 0;
        int picture = 0;
        std::vector<Part> parts;
    };
    ModelState model_states[2][kObjectCount][4];
    std::vector<Part> new_parts;
    uint32_t drawn_model = 0;
    gpr drawn_from = 0;

    struct TextureState {
        uint32_t series;
        uint32_t buffer; // of the picture this is for
        float place;     // in the series, by its texture's number
        float moved;     // since the picture before
    };
    TextureState texture_states[kTextureCount]{};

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
        void skip_matrix(uint32_t address) { cmd(0x64000036, address); } // gEXSkipMatrix
    };

    // Tells RT64 how the object's animated textures move. The series (bytes): 4 the textures' numbers and
    // 8 the palettes' by step, 0 how many updates each step is shown, 12 and 16 where the numbers' data is in
    // the file (20), 24 the number of steps, 25 the one it goes on from after the last.
    void texture_motion(uint8_t* rdram, List& list, uint32_t address) {
        for (uint32_t i = 0; i < 4; i++) {
            const int index = MEM_H(kObjectTextures + i * 2, kseg0(address));
            if (index < 0 || index >= (int)kTextureCount) {
                continue;
            }
            const gpr texture = kseg0(kTextures + index * 8);
            const uint32_t series_address = (uint32_t)MEM_W(0, texture);
            if (series_address == 0 || MEM_BU(7, texture) != part) {
                continue;
            }
            const gpr series = kseg0(series_address);
            const int steps = MEM_B(24, series);
            const int step = MEM_BU(5, texture);
            const uint32_t times = (uint32_t)MEM_W(0, series);
            const uint32_t numbers = (uint32_t)MEM_W(4, series);
            const uint32_t palettes = (uint32_t)MEM_W(8, series);
            if (steps < 3 || step >= steps || MEM_B(25, series) != 0 || times == 0 || numbers == 0 || palettes == 0) {
                continue;
            }

            // The part of its time the step has had, of which the texture counts down the rest.
            const int time = std::max<int>(MEM_BU(step, kseg0(times)), 1);
            const int waited = std::clamp(time - 1 - (int)MEM_BU(4, texture), 0, time - 1);
            const float place = step + (float)waited / time;
            TextureState& state = texture_states[index];
            const uint32_t buffer = (uint32_t)MEM_W(0, kseg0(kPictureBuffer));
            if (state.series != series_address) {
                state = { series_address, buffer, place, 1.0f / time };
            }
            else if (state.buffer != buffer) {
                // It stands still while the game is paused.
                float moved = place - state.place;
                if (moved < 0.0f) {
                    moved += steps;
                }
                state = { series_address, buffer, place, moved <= 1.0f ? moved : 0.0f };
            }

            const int before = (step == 0 ? steps : step) - 1;
            const uint32_t file = (uint32_t)MEM_W(0, kseg0(kFiles + MEM_H(20, series) * 8));
            const auto data = [&](uint32_t numbers_address, int offsets, int at_step) {
                const int number = MEM_BU(at_step, kseg0(numbers_address));
                return (file + (uint32_t)MEM_W(number * 4, kseg0((uint32_t)MEM_W(offsets, series)))) & 0xFFFFFF;
            };
            const float to = place - step;
            const int from_bits = (int)std::lround((to - state.moved) * 256.0f);
            const int to_bits = (int)std::lround(to * 256.0f);
            // gEXSetTextureMotion
            list.cmd(0x64000035, data(numbers, 12, step));
            list.cmd(data(numbers, 12, before), data(palettes, 16, step));
            list.cmd(data(palettes, 16, before), ((uint32_t)(from_bits & 0xFFFF) << 16) | (uint32_t)(to_bits & 0xFFFF));
        }
    }

    double dot(const double* a, const double* b) {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    }

    void cross(const double* a, const double* b, double* out) {
        out[0] = a[1] * b[2] - a[2] * b[1];
        out[1] = a[2] * b[0] - a[0] * b[2];
        out[2] = a[0] * b[1] - a[1] * b[0];
    }

    // Finds the parts that jumped since the last picture sent among what's drawn from drawn_from on.
    void skip_jumped_parts(uint8_t* rdram, List& list) {
        const int picture = bmh_next_sent_picture();
        if (picture == 0 || object >= kObjectCount || part >= 4 || drawn_from == 0) {
            return;
        }
        new_parts.clear();
        for (gpr at = drawn_from; at < list.head; at += 8) {
            if (((uint32_t)MEM_W(0, at) >> 16) != 0x0102) { // gSPMatrix: a model's, loaded
                continue;
            }
            const uint32_t address = (uint32_t)MEM_W(4, at);
            const gpr matrix = kseg0(0x80000000 | (address & 0x7FFFFF));
            const auto value = [&](int i) { return MEM_H(i * 2, matrix) + MEM_HU(32 + i * 2, matrix) / 65536.0; };
            Part now{};
            now.address = address;
            now.size = std::sqrt(value(0) * value(0) + value(1) * value(1) + value(2) * value(2));
            for (int i = 0; i < 3; i++) {
                // From in front of the camera back to the world.
                now.place[i] = value(12) * last_camera.right[i] + value(13) * last_camera.up[i] +
                    value(14) * last_camera.look[i] + last_camera.eye[i];
            }
            now.shrunk = 1.0;
            new_parts.push_back(now);
        }

        ModelState& state = model_states[player2 ? 1 : 0][object][part];
        if (state.model == drawn_model && state.picture + 1 == picture && state.parts.size() == new_parts.size()) {
            size_t jumped = 0, far = 0;
            double others = 0.0;
            const auto jumps = [](const Part& now, const Part& before) {
                return now.moved > kPartJump && now.moved > kJumpTimes * std::max(before.moved, kLeastMove);
            };
            for (size_t i = 0; i < new_parts.size(); i++) {
                Part& now = new_parts[i];
                const Part& before = state.parts[i];
                double distance = 0.0;
                for (int j = 0; j < 3; j++) {
                    distance += (now.place[j] - before.place[j]) * (now.place[j] - before.place[j]);
                }
                now.moved = std::sqrt(distance);
                now.shrunk = now.size / std::max(before.size, 1e-6);
                if (jumps(now, before)) {
                    jumped++;
                    far += now.moved > kModelJump ? 1 : 0;
                }
            }
            const auto vanishes = [](const Part& now, const Part& before) {
                return now.shrunk < kShrink && before.shrunk > 2.0 * kShrink && before.size > kHidden;
            };
            for (size_t i = 0; i < new_parts.size(); i++) {
                if (!jumps(new_parts[i], state.parts[i]) && !vanishes(new_parts[i], state.parts[i])) {
                    others = std::max(others, new_parts[i].moved);
                }
            }
            const bool alone = jumped <= kMostParts && new_parts.size() > 2 * kMostParts && others < kOthersMove;
            const bool whole_model = jumped * 2 > new_parts.size() && far == jumped;
            for (const Part& now : new_parts) {
                const Part& before = state.parts[&now - new_parts.data()];
                if (vanishes(now, before) || (jumps(now, before) && (alone || before.size < kHidden || whole_model))) {
                    list.skip_matrix(now.address);
                }
            }
        }
        state.model = drawn_model;
        state.picture = picture;
        state.parts.swap(new_parts);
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
        camera.right[i] = right[i];
        camera.up[i] = up[i];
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
    if (object < kObjectCount) {
        texture_motion(rdram, list, kObjects + object * kObjectSize);
    }
    list.group(id, true, false, true);
    drawn_model = model;
    drawn_from = list.head;
}

extern "C" void bmh_object_end(uint8_t* rdram, uint32_t at) {
    List list(rdram, kseg0(at));
    skip_jumped_parts(rdram, list);
    list.pop_group();
    drawn_from = 0;
}
