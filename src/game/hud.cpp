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
// While anything is anchored, the scissor is widened to the whole window, or
// RT64 would clip the anchored rectangles to the 4:3 area. How far out the
// anchors go is the Graphics tab's HUD Ratio (RT64's extended aspect ratio):
// Original keeps the HUD in the 4:3 area, Clamp 16:9 (the default) puts it
// at the window's edges up to 16:9, Full at the edges of any window.
//
// Hooks (bmh.*.toml): bmh_hud_begin before the scene draw's HUD call,
// bmh_hud_end after it (player 2's rows are drawn there, still anchored),
// and bmh_hud_element at the start of both helpers.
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
    };
    const Places us_places = { us_func_8006F570, us_func_8006F664, 0x80177A10 };
    const Places jp_places = { jp_func_8006F650, jp_func_8006F744, 0x801779F8 };
    const Places eu_places = { eu_func_8006F580, eu_func_8006F674, 0x80177A10 };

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
    constexpr uint16_t kOriginRight = 0x400; // G_EX_ORIGIN_RIGHT
    constexpr uint16_t kOriginNone = 0x800;  // G_EX_ORIGIN_NONE
    // RT64 adds the framebuffer width to right-anchored coordinates, so they
    // are given from the right edge: -320 in 10.2 fixed point.
    constexpr int16_t kRightOriginShift = -320 * 4;

    enum class Align { None, Left, Right };

    bool in_hud = false;
    bool drawing_player2 = false;
    Align emitted = Align::None;
    bool scissor_pushed = false;

    gpr kseg0(uint32_t address) {
        return (gpr)(int32_t)address;
    }

    void emit(uint8_t* rdram, Align align) {
        if (align == emitted) {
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
        if (align != Align::None && !scissor_pushed) {
            cmd(0x64000017, 0); // gEXPushScissor
            // gEXSetScissor(G_SC_NON_INTERLACE, LEFT, RIGHT, 0, 0, 0, 240): the whole window.
            cmd(0x64000005, (kOriginLeft << 2) | (kOriginRight << 14));
            cmd(0, 240u * 4);
            scissor_pushed = true;
        }
        uint16_t origin = kOriginNone;
        int16_t offset = 0;
        if (align == Align::Left) {
            origin = kOriginLeft;
        } else if (align == Align::Right) {
            origin = kOriginRight;
            offset = kRightOriginShift;
        }
        cmd(0x64000006, (origin & 0xFFF) | ((origin & 0xFFF) << 12)); // gEXSetRectAlign
        cmd((uint32_t)(uint16_t)offset << 16, (uint32_t)(uint16_t)offset << 16);
        if (align == Align::None && scissor_pushed) {
            cmd(0x64000018, 0); // gEXPopScissor
            scissor_pushed = false;
        }
        MEM_W(0, kseg0(kDisplayListHead)) = (int32_t)(uint32_t)head;
        emitted = align;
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
    (void)rdram;
    (void)ctx;
    in_hud = true;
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
    emit(rdram, x < 160 ? Align::Left : Align::Right);
}

extern "C" void bmh_hud_end(uint8_t* rdram, void* ctx) {
    drawing_player2 = true;
    bmh::coop::draw_hud(rdram, static_cast<recomp_context*>(ctx));
    drawing_player2 = false;
    emit(rdram, Align::None);
    in_hud = false;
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
