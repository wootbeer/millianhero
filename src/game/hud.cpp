// The HUD in widescreen, and helpers that draw with the HUD's own sprites
// (player 2's rows, src/game/coop.cpp).
//
// With RT64's Expand aspect ratio the 3D view fills the window, but 2D
// rectangles stay in the centred 4:3 area, so the HUD sat in from the sides.
// The HUD (func_80070B1C, Japan func_80070BFC) draws every element with two
// helpers: a sprite (func_8006F570: sprite, x, y, scale x, scale y) and a
// number (func_8006F664: number, ?, x, y, scale x, scale y, digits). Hooked
// at their start while the HUD draws, each element gets RT64's
// gEXSetRectAlign by its x: left of the middle anchored to the window's left
// edge, the rest to the right edge, keeping their distance from that edge.
// The icon of the item Bomberman wears or holds, at the top, stays in the middle,
// and is moved the 4 pixels right that the game's own place is off it.
// While anything is anchored, the scissor is widened to the whole window, or
// RT64 would clip the anchored rectangles to the 4:3 area. How far out the
// anchors go is the Graphics tab's HUD Ratio (RT64's extended aspect ratio):
// Original keeps the HUD in the 4:3 area, Clamp 16:9 (the default) puts it
// at the window's edges up to 16:9, Full at the edges of any window.
//
// At the end of a stage the score goes from the top right to the middle as it grows, where the clear points are
// drawn next to it, without an anchor. Its anchor moves with it, the same for all its digits.
//
// Hooks (bmh.*.toml): bmh_hud_begin before the scene draw's HUD call,
// bmh_hud_end after it (player 2's rows are drawn there, still anchored),
// and bmh_hud_element and bmh_hud_number at the start of the two helpers.
#include <algorithm>
#include <cstdint>
#include <cstring>

#include "recomp.h"

#include "bmh_coop.h"
#include "bmh_hud.h"
#include "bmh_recomp_hooks.h"
#include "bmh_versions.h"

extern "C" void us_func_8006F570(uint8_t* rdram, recomp_context* ctx);
extern "C" void us_func_8006F664(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_func_8006F580(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_func_8006F674(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_8006F650(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_func_8006F744(uint8_t* rdram, recomp_context* ctx);

namespace {
    using GameFunc = void (*)(uint8_t*, recomp_context*);

    struct Places {
        GameFunc sprite, number;
        uint32_t slide; // s16: how far the HUD has slid out (top up, bottom down)
        uint32_t score; // s32: how far the score has gone to the middle, of 15
    };
    const Places us_places = { us_func_8006F570, us_func_8006F664, 0x80177A10, 0x80177A4C };
    const Places jp_places = { jp_func_8006F650, jp_func_8006F744, 0x801779F8, 0x80177A0C };
    const Places eu_places = { eu_func_8006F580, eu_func_8006F674, 0x80177A10, 0x80177A4C };

    const Places* places() {
        switch (bmh::running_version()) {
            case bmh::Version::US: return &us_places;
            case bmh::Version::JP: return &jp_places;
            case bmh::Version::EU: return &eu_places;
            default: return nullptr;
        }
    }

    constexpr uint32_t kDisplayListHead = 0x8016E0FC; // gMasterDisplayList, every version

    constexpr uint16_t kOriginLeft = 0x0;    // G_EX_ORIGIN_LEFT
    constexpr uint16_t kOriginCenter = 0x200; // G_EX_ORIGIN_CENTER
    constexpr uint16_t kOriginRight = 0x400; // G_EX_ORIGIN_RIGHT
    constexpr uint16_t kOriginNone = 0x800;  // G_EX_ORIGIN_NONE
    // An origin is a place in the window in 1/1024 of its width. RT64 adds as much of the framebuffer's
    // width to the coordinates, so that is taken off them.
    constexpr int origin_shift(uint16_t origin) {
        return -(320 * 4 * origin) / 0x400;
    }

    constexpr int kItemX = 0x90;     // the item's icon; nothing else is drawn there
    constexpr int kItemMiddle = 148; // it's 24 wide

    constexpr int kScoreDigits = 5;
    constexpr int kScoreSteps = 15;

    bool in_hud = false;
    bool drawing_player2 = false;
    uint16_t emitted = kOriginNone;
    int score_digits = 0; // of the score, still to be drawn
    bool scissor_pushed = false;

    gpr kseg0(uint32_t address) {
        return (gpr)(int32_t)address;
    }

    void emit(uint8_t* rdram, uint16_t origin) {
        if (origin == emitted) {
            return;
        }
        gpr head = kseg0((uint32_t)MEM_W(0, kseg0(kDisplayListHead)));
        auto cmd = [&](uint32_t w0, uint32_t w1) {
            MEM_W(0, head) = (int32_t)w0;
            MEM_W(4, head) = (int32_t)w1;
            head += 8;
        };
        // gEXEnable: the microcode's no-op (0x00 in BMH's F3DEX) with RT64's
        // magic number, registering opcode 0x64 (free in F3DEX).
        cmd(0x00525464, 0x10000064);
        if (origin != kOriginNone && !scissor_pushed) {
            cmd(0x64000017, 0); // gEXPushScissor
            // gEXSetScissor(G_SC_NON_INTERLACE, LEFT, RIGHT, 0, 0, 0, 240): the whole window.
            cmd(0x64000005, (kOriginLeft << 2) | (kOriginRight << 14));
            cmd(0, 240u * 4);
            scissor_pushed = true;
        }
        const int16_t offset = origin == kOriginNone ? 0 : (int16_t)origin_shift(origin);
        cmd(0x64000006, (origin & 0xFFF) | ((origin & 0xFFF) << 12)); // gEXSetRectAlign
        cmd((uint32_t)(uint16_t)offset << 16, (uint32_t)(uint16_t)offset << 16);
        if (origin == kOriginNone && scissor_pushed) {
            cmd(0x64000018, 0); // gEXPopScissor
            scissor_pushed = false;
        }
        MEM_W(0, kseg0(kDisplayListHead)) = (int32_t)(uint32_t)head;
        emitted = origin;
    }

    // Marks what's drawn from here on as the HUD or not, for the Graphics tab's Smooth HUD and Smooth Menus.
    void mark(uint8_t* rdram, bool hud) {
        gpr head = kseg0((uint32_t)MEM_W(0, kseg0(kDisplayListHead)));
        MEM_W(0, head) = 0x00525464; // gEXEnable, as above
        MEM_W(4, head) = 0x10000064;
        MEM_W(8, head) = 0x6400000F; // gEXForceTrueBilerp(G_EX_BILERP_HUD or NONE)
        MEM_W(12, head) = hud ? 3 : 0;
        MEM_W(0, kseg0(kDisplayListHead)) = (int32_t)((uint32_t)head + 16);
    }

    // Calls a game function with arguments past a0-a3 on the stack.
    template <typename F>
    void with_stack_args(recomp_context* ctx, F&& fill_and_call) {
        ctx->r29 -= 0x28;
        fill_and_call(ctx->r29);
        ctx->r29 += 0x28;
    }

    uint32_t float_bits(float f) {
        uint32_t v;
        std::memcpy(&v, &f, 4);
        return v;
    }
}

extern "C" void bmh_hud_begin(uint8_t* rdram, void* ctx) {
    (void)ctx;
    in_hud = true;
    mark(rdram, true);
}

extern "C" void bmh_hud_element(uint8_t* rdram, void* ctx, int x) {
    if (!in_hud) {
        return;
    }
    // Co-op: the game's bomb and fire row is player 1's, and goes up to make room for player 2's
    // under it. The sprite helper has x and y in a1 and a2, the number's in a2 and a3.
    if (!drawing_player2 && x >= 0xE0 && bmh::coop::hud_shown(rdram)) {
        recomp_context* game = static_cast<recomp_context*>(ctx);
        gpr& y = (int32_t)game->r5 == x ? game->r6 : game->r7;
        const int from_top = (int32_t)y - bmh::hud::slide(rdram);
        if (from_top >= 0xB8 && from_top < 0xD8) {
            y = (gpr)((int32_t)y - bmh::coop::kHudRow);
        }
    }
    // Each digit of a number is drawn with the sprite helper, which comes here too.
    if (score_digits > 0) {
        score_digits--;
        return;
    }
    if (x == kItemX) {
        static_cast<recomp_context*>(ctx)->r5 = kItemMiddle;
        emit(rdram, kOriginCenter);
        return;
    }
    emit(rdram, x < 160 ? kOriginLeft : kOriginRight);
}

// The number of digits is on the stack, past the helper's own part of it (0x30 bytes).
extern "C" void bmh_hud_number(uint8_t* rdram, void* ctx, int x) {
    const Places* at = places();
    if (in_hud && !drawing_player2 && at != nullptr) {
        const int moved = std::clamp((int)MEM_W(0, kseg0(at->score)), 0, kScoreSteps);
        if (moved > 0 && MEM_W(0x48, static_cast<recomp_context*>(ctx)->r29) == kScoreDigits) {
            emit(rdram, (uint16_t)(kOriginRight - (kOriginRight - kOriginCenter) * moved / kScoreSteps));
            score_digits = kScoreDigits;
            return;
        }
    }
    bmh_hud_element(rdram, ctx, x);
}

extern "C" void bmh_hud_end(uint8_t* rdram, void* ctx) {
    drawing_player2 = true;
    bmh::coop::draw_hud(rdram, static_cast<recomp_context*>(ctx));
    drawing_player2 = false;
    emit(rdram, kOriginNone);
    in_hud = false;
    score_digits = 0;
    // The rest of the results is drawn next, beside the score. RT64 forgets the mark after each picture.
    const Places* at = places();
    if (at == nullptr || MEM_W(0, kseg0(at->score)) <= 0) {
        mark(rdram, false);
    }
}

int bmh::hud::slide(uint8_t* rdram) {
    const Places* at = places();
    return at != nullptr ? (int16_t)MEM_H(0, kseg0(at->slide)) : 0;
}

void bmh::hud::draw_sprite(uint8_t* rdram, recomp_context* ctx, int sprite, int x, int y) {
    const Places* at = places();
    if (at == nullptr) {
        return;
    }
    with_stack_args(ctx, [&](gpr sp) {
        MEM_W(0x10, sp) = (int32_t)float_bits(1.0f);
        ctx->r4 = sprite;
        ctx->r5 = x;
        ctx->r6 = y;
        ctx->r7 = (int32_t)float_bits(1.0f);
        at->sprite(rdram, ctx);
    });
}

void bmh::hud::draw_number(uint8_t* rdram, recomp_context* ctx, int number, int x, int y, int digits) {
    const Places* at = places();
    if (at == nullptr) {
        return;
    }
    with_stack_args(ctx, [&](gpr sp) {
        MEM_W(0x10, sp) = (int32_t)float_bits(1.0f);
        MEM_W(0x14, sp) = (int32_t)float_bits(1.0f);
        MEM_W(0x18, sp) = digits;
        ctx->r4 = number;
        ctx->r5 = 0;
        ctx->r6 = x;
        ctx->r7 = y;
        at->number(rdram, ctx);
    });
}
