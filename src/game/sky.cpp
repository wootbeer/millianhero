// The sky in widescreen. BMH's sky is a picture (a quarter of the screen's
// resolution, up to 320 wide), drawn as two texture rectangles 320 wide that
// scroll with the camera: in a wider window the sides stayed empty. Every
// sky picture repeats sideways (the game copies its first 80 columns after
// its last for that), so it's drawn again to the left and to the right,
// as far on as the middle is wide.
//
// The game's picture also starts up to 8 pixels from the left and 4 from the
// top as it scrolls, and its last column is wrong (it reads a texel past the
// ones loaded): a TV's overscan hid that. And the N64 moves it by whole pixels,
// which are several of the window's. So the picture is drawn here instead, in
// tiles that always hold the same part of it. Each loads some texels more on
// every side: filtering and Texture Enhancement see what's next to it, and no
// seams show. The tiles overlap, and RT64 puts them exactly where they belong.
//
// They're also given how far the sky moved since the picture before, and RT64
// slides them in the pictures it makes in between (lib-patches/rt64/0050), or
// the sky moved half as often as the scenery in front of it.
//
// The sky with waves is still the game's own, copied: each line is moved by
// itself. Each copy ends early, where the next begins, and a pass underneath
// from the picture's row above fills the top. See kWaveCut.
//
// Hooks (bmh.*.toml): bmh_sky_draw at the start of both draw functions
// (the standard sky and the one with waves), instead of the rest of them
// when it returns true; x and y in f12 and f14, the picture's width with the
// 80 columns in a2. The same is drawn at any window size, so netplay's PCs
// agree.
#include <algorithm>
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
    constexpr float kScreenHeight = 240.0f;
    // What a window of 32:9 shows, from the N64's left edge.
    constexpr float kMostLeft = -272.0f;
    constexpr float kMostWide = 592.0f;

    // The tiles, in texels, each 4 pixels wide and high. With the margins they
    // just fit the 2 KB the N64 has for textures with a palette.
    constexpr int kTileWidth = 64;
    constexpr int kTileHeight = 36;
    constexpr int kMargin = 4;
    // How many pixels they overlap, to the right and down.
    constexpr int kOverlap = 2;

    // For a sky the tiles aren't meant for, and the waves: from one copy to
    // the next. The scroll moves the start within 8 pixels. The last 8 are cut
    // off: the bad column, and so that no copy is just as wide as the N64's
    // screen, which RT64 would stretch over the window (that hid the blank
    // sides whenever the scroll was at a multiple of 8).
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
        // gEXSetRectMotion: in pixels, how far it moved and how far it is from its rectangle's whole pixels.
        void motion(float right, float down, float offset_x, float offset_y) {
            const auto pair = [](float x, float y) {
                return ((uint32_t)(uint16_t)(int16_t)std::lround(x * 64.0f) << 16) | (uint16_t)(int16_t)std::lround(y * 64.0f);
            };
            cmd(0x64000034, pair(right, down));
            cmd(1, pair(offset_x, offset_y));
        }
        void no_motion() {
            cmd(0x64000034, 0);
            cmd(0, 0);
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

    // The standard sky at x and y, in place of the game's texture rectangles from `begin` on, which its render modes come
    // before. The picture is `width` texels wide before it repeats. False if there were none.
    bool draw_tiles(uint8_t* rdram, gpr begin, float x, float y, int width, int height, float right, float down) {
        List list(rdram);
        // gDPSetTextureImage of the picture, as 8 bits for its pairs of texels.
        gpr first = begin;
        while (first < list.head && ((uint32_t)MEM_W(0, first) >> 16) != 0xFD48) {
            first += 8;
        }
        if (first >= list.head) {
            return false;
        }
        const uint32_t image = (uint32_t)MEM_W(0, first);
        const uint32_t image_address = (uint32_t)MEM_W(4, first);
        list.head = first;

        const float whole_x = std::ceil(x), whole_y = std::ceil(y);
        list.motion(right, down, whole_x - x, whole_y - y);

        // What the window shows, and what it showed before.
        const float left_edge = std::fmin(kMostLeft, kMostLeft + right);
        const float right_edge = std::fmax(kMostWide, kMostWide + right);
        const float top_edge = std::fmin(0.0f, down);
        const float bottom_edge = std::fmax(kScreenHeight, kScreenHeight + down);
        const int first_copy = (int)std::floor((left_edge + x) / (float)(width * 4));
        const int last_copy = (int)std::floor((right_edge + x) / (float)(width * 4));

        for (int row = 0; row < height; row += kTileHeight) {
            const int rows = std::min(kTileHeight, height - row);
            const float at_y = (float)(row * 4) - y;
            if (at_y >= bottom_edge || at_y + (float)(rows * 4) <= top_edge) {
                continue;
            }
            const int load_row = std::max(row - kMargin, 0);
            const int load_rows = std::min(row + rows + kMargin, height) - load_row;

            for (int column = 0; column < width; column += kTileWidth) {
                const int columns = std::min(kTileWidth, width - column);
                bool loaded = false;

                for (int copy = first_copy; copy <= last_copy; copy++) {
                    const int place = (copy * width + column) * 4;
                    const float at_x = (float)place - x;
                    if (at_x >= right_edge || at_x + (float)(columns * 4) <= left_edge) {
                        continue;
                    }
                    if (!loaded) {
                        loaded = true;
                        // The picture's first columns come again after its last.
                        const int load_column = column - kMargin + (column < kMargin ? width : 0);
                        const int load_columns = columns + 2 * kMargin;
                        const uint32_t line = (uint32_t)((load_columns / 2 + 7) / 8) << 9;
                        list.cmd(image, image_address);
                        list.cmd(0xF5480000 | line, 0x07000000);                           // gDPSetTile, to load it
                        list.cmd(0xE6000000, 0);                                           // gDPLoadSync
                        list.cmd(0xF4000000 | ((uint32_t)(load_column * 2) << 12) | (uint32_t)(load_row * 4),
                            0x07000000 | ((uint32_t)((load_column + load_columns) * 2 - 4) << 12) |
                            (uint32_t)((load_row + load_rows - 1) * 4));                   // gDPLoadTile
                        list.cmd(0xE7000000, 0);                                           // gDPPipeSync
                        list.cmd(0xF5400000 | line, 0);                                    // gDPSetTile, to draw it
                        list.cmd(0xF2000000, ((uint32_t)((load_columns - 1) * 4) << 12) |
                            (uint32_t)((load_rows - 1) * 4));                              // gDPSetTileSize
                    }
                    // gSPTextureRectangle, a quarter of a texel a pixel.
                    list.shift(place - (int)whole_x, row * 4 - (int)whole_y);
                    list.cmd(0xE4000000 | ((uint32_t)((columns * 4 + kOverlap) * 4) << 12) |
                        (uint32_t)((rows * 4 + kOverlap) * 4), 0);
                    list.cmd(0xB4000000, ((uint32_t)(kMargin * 32) << 16) | (uint32_t)((row - load_row) * 32));
                    list.cmd(0xB3000000, 0x01000100);
                }
            }
        }
        return true;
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
    }
    // The picture's height is in a3, a quarter of the screen's resolution.
    const int height = (int)ctx->r7;
    bool tiled = false;
    if (!wave && y + kScreenHeight <= (float)(height * 4) && ((int)ctx->r6 & 3) == 0) {
        const gpr begin = List(rdram).head;
        draw(rdram, ctx);
        tiled = draw_tiles(rdram, begin, x, y, (int)saved.r6 - 80, height, right, down);
        if (!tiled) {
            List list(rdram);
            list.head = begin;
        }
    }
    if (!tiled) {
        if (above != y) {
            row(above);
        }
        row(y);
    }
    {
        List list(rdram);
        list.shift(0);
        list.no_motion();
        list.cmd(0x64000018, 0); // gEXPopScissor
    }
    *ctx = saved;
    drawing = false;
    return 1;
}
