// The sky in widescreen. BMH's sky is a picture (a quarter of the screen's
// resolution, up to 320 wide), drawn as two texture rectangles 320 wide that
// scroll with the camera: in a wider window the sides stayed empty. Every
// sky picture repeats sideways (the game copies its first 80 columns after
// its last for that), so it's drawn again to the left and to the right,
// as far on as the middle is wide.
//
// The game's picture also starts up to 8 pixels from the left and 4 from the
// top as it scrolls, and its last column is wrong (it reads a texel past the
// ones loaded): a TV's overscan hid that. So each copy ends 8 pixels early,
// where the next begins, and a pass underneath from the picture's row above
// fills the top. The waves smear more of both ends: see kWaveCut.
//
// The rectangles are given how far the sky moved since the picture before, and
// RT64 slides them in the pictures it makes in between (lib-patches/rt64/0038),
// or the sky moved half as often as the scenery in front of it. Where it moved
// up or down, copies above and below fill what sliding uncovers.
//
// Hooks (bmh.*.toml): bmh_sky_draw at the start of both draw functions
// (the standard sky and the one with waves), instead of the rest of them
// when it returns true; x and y in f12 and f14, the picture's width with the
// 80 columns in a2. The same is drawn at any window size, so netplay's PCs
// agree.
#include <cmath>
#include <cstdint>
#include <cstring>

#include "recomp.h"
#include "bmh_recomp_hooks.h"
#include "bmh_versions.h"

extern "C" void us_func_8006C428(uint8_t* rdram, recomp_context* ctx);
extern "C" void us_func_8006CC5C(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_func_8006C438(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_func_8006CC6C(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_8006C508(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_8006CD3C(uint8_t* rdram, recomp_context* ctx);

namespace {
    using GameFunc = void (*)(uint8_t*, recomp_context*);

    constexpr uint32_t kDisplayListHead = 0x8016E0FC; // gMasterDisplayList, every version
    constexpr uint32_t kWavePhaseUs = 0x80177A14;     // f32, moved on by each wave draw (Europe too)
    constexpr uint32_t kWavePhaseJp = 0x801779D4;
    constexpr float kScreenWidth = 320.0f;
    // From one copy to the next: the scroll moves the start within 8 pixels.
    // The last 8 are cut off: the bad column, and so that no copy is just as
    // wide as the N64's screen, which RT64 would stretch over the window
    // (that hid the blank sides whenever the scroll was at a multiple of 8).
    constexpr int kCut = 8;
    constexpr int kStep = 320 - kCut;
    // The waves move each line up to 5 texels (20 pixels) sideways, past the
    // texels loaded, which smeared both ends of each copy: they're cut off
    // here, and the copies are that much closer.
    constexpr int kWaveCut = 24;
    constexpr int kWaveStep = 320 - 2 * kWaveCut;

    // More than this at once is a cut to another view, not a turn (30 degrees sideways).
    constexpr float kMostRight = 106.0f;
    constexpr float kMostDown = 40.0f;

    bool drawing = false;

    // Where the sky was in the last picture drawn.
    struct {
        uint32_t picture = 0;
        float x = 0.0f, y = 0.0f, width = 0.0f;
    } last;

    gpr kseg0(uint32_t address) {
        return (gpr)(int32_t)address;
    }

    struct List {
        uint8_t* rdram;
        gpr head;
        explicit List(uint8_t* rdram) : rdram(rdram), head(kseg0((uint32_t)MEM_W(0, kseg0(kDisplayListHead)))) {}
        ~List() { MEM_W(0, kseg0(kDisplayListHead)) = (int32_t)(uint32_t)head; }
        void cmd(uint32_t w0, uint32_t w1) {
            MEM_W(0, head) = (int32_t)w0;
            MEM_W(4, head) = (int32_t)w1;
            head += 8;
        }
        // gEXSetRectAlign, no origin: rectangles moved sideways by whole pixels.
        void shift(int pixels, int down = 0) {
            const uint32_t offset = ((uint32_t)(uint16_t)(int16_t)(pixels * 4) << 16) | (uint16_t)(int16_t)(down * 4);
            cmd(0x64000006, 0x800 | (0x800 << 12));
            cmd(offset, offset);
        }
        // gEXSetRectMotion: in pixels.
        void motion(float right, float down) {
            cmd(0x64000034, ((uint32_t)(uint16_t)(int16_t)std::lround(right * 16.0f) << 16) |
                (uint16_t)(int16_t)std::lround(down * 16.0f));
        }
    };

    // Cuts pixels off the ends of the texture rectangles from `begin` to `end`.
    void cut(uint8_t* rdram, gpr begin, gpr end, int left, int right) {
        for (gpr at = begin; at < end; at += 8) {
            // gSPTextureRectangle: 0xE4, lrx, lry; tile, ulx, uly; then S and
            // T in the next command's second word.
            if (((uint32_t)MEM_W(0, at) >> 24) != 0xE4) {
                continue;
            }
            MEM_W(0, at) = MEM_W(0, at) - ((right * 4) << 12);
            MEM_W(4, at) = MEM_W(4, at) + ((left * 4) << 12);
            // A quarter of a texel a pixel, in 1/32 texels.
            const uint32_t st = (uint32_t)MEM_W(12, at);
            MEM_W(12, at) = (int32_t)((((st >> 16) + left * 8) << 16) | (st & 0xFFFF));
            at += 16;
        }
    }
}

// `wave`: the sky with waves. Whether it drew the sky.
extern "C" int bmh_sky_draw(uint8_t* rdram, void* ctx_ptr, int wave) {
    if (drawing) {
        return 0;
    }
    recomp_context* ctx = (recomp_context*)ctx_ptr;
    const bool jp = bmh::running_version() == bmh::Version::JP;
    GameFunc draw = wave ? us_func_8006CC5C : us_func_8006C428;
    if (jp) {
        draw = wave ? jp_func_8006CD3C : jp_func_8006C508;
    }
    else if (bmh::running_version() == bmh::Version::EU) {
        draw = wave ? eu_func_8006CC6C : eu_func_8006C438;
    }
    const float x = ctx->f12.fl;
    const float y = ctx->f14.fl;
    const float picture = (float)(((int)ctx->r6 - 80) * 4); // on screen
    // NaN too: leave anything odd to the game alone.
    if (!(picture >= kScreenWidth && x >= 0.0f && y >= 0.0f)) {
        return 0;
    }

    const gpr phase_address = kseg0(jp ? kWavePhaseJp : kWavePhaseUs);
    const int32_t phase = MEM_W(0, phase_address);
    const recomp_context saved = *ctx;
    const int step = wave ? kWaveStep : kStep;
    // How far it moved on screen since the last picture. A higher x or y shows what's further right or down.
    float right = 0.0f, down = 0.0f;
    const uint32_t number = (uint32_t)bmh_picture_number();
    if (!wave && last.width == picture && number - last.picture <= 1) {
        right = std::remainder(last.x - x, picture);
        down = last.y - y;
        if (std::fabs(right) > kMostRight || std::fabs(down) > kMostDown) {
            right = down = 0.0f;
        }
    }
    last = { number, x, y, picture };

    // One row of copies, all at the same point of the waves, `lower` pixels down.
    auto row = [&](float row_y, int lower = 0) {
        for (int copy = -1; copy <= 1; copy++) {
            List(rdram).shift(copy * step, lower);
            MEM_W(0, phase_address) = phase;
            *ctx = saved;
            ctx->f12.fl = std::fmod(x + (float)(copy * step) + picture, picture);
            ctx->f14.fl = row_y;
            const gpr begin = List(rdram).head;
            draw(rdram, ctx);
            // Not the outer ends: with them the copies reach across 32:9.
            const int ends = wave ? kWaveCut : 0;
            cut(rdram, begin, List(rdram).head, copy != -1 ? ends : 0, copy != 1 ? (wave ? kWaveCut : kCut) : 0);
        }
    };

    const float above = std::floor(y / 4.0f) * 4.0f;
    drawing = true;
    {
        List list(rdram);
        // gEXEnable (src/game/hud.cpp), gEXPushScissor and gEXSetScissor from
        // the window's left edge to its right (lib-patches/rt64/0030), not the
        // HUD's.
        list.cmd(0x00525464, 0x10000064);
        list.cmd(0x64000017, 0);
        list.cmd(0x64000005, (0x500u << 2) | (0x600u << 14));
        list.cmd(0, 240u * 4);
        list.motion(right, down);
    }
    if (down != 0.0f) {
        // Sliding back from here: down uncovers the top, up the bottom. The picture's height is in a3, a
        // quarter of the screen's resolution.
        const int more = (int)std::ceil(std::fabs(down) / 4.0f) * 4;
        const float bottom = (float)((int)ctx->r7 * 4 - 240);
        if (down < 0.0f && y - more >= 0.0f) {
            row(y - more, -more);
        }
        else if (down > 0.0f && y + more <= bottom) {
            row(y + more, more);
        }
    }
    if (above != y) {
        row(above);
    }
    row(y);
    {
        List list(rdram);
        list.shift(0);
        list.motion(0.0f, 0.0f);
        list.cmd(0x64000018, 0); // gEXPopScissor
    }
    *ctx = saved;
    drawing = false;
    return 1;
}
