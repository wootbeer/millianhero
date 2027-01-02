// Free Camera (Controls tab, off by default): the right stick and the mouse turn the camera.
//
// The game has a look around of its own (us_func_800723EC, after each frame's camera): while Bomberman stands
// still the C buttons turn the picture up to 30 degrees to either side and 20 up, over the camera's own
// angles, and letting go turns it back. It also draws more of the stage while turned, and the stages are
// made to be seen that far round. So this is that same turn, within the same limits, but at any speed, also
// while moving, and it stays where it's put. Walking goes by the turned camera, as the game does it.
//
// On foot only: not in the vehicles, which have cameras of their own, nor against bosses or in story scenes.
// There, and with the option off, the game's own look around is as it was.
//
// Player 1 has the camera. In netplay the turn goes with their controller read (extras), so both
// games turn at the same frame; out of it, it's taken as the camera is made, for the least delay.
//
// Hooks (bmh.*.toml): bmh_free_camera where the game has moved its turn and is about to use it, and
// bmh_free_camera_reset as a stage's camera starts.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include "SDL.h"
#else
#include "SDL2/SDL.h"
#endif

#include "recomp.h"
#include "recompinput/input_events.h"
#include "recompinput/input_state.h"
#include "recompinput/profiles.h"

#include "bmh_config.h"
#include "bmh_debug_log.h"
#include "bmh_free_camera.h"
#include "bmh_netplay.h"
#include "bmh_recomp_hooks.h"
#include "bmh_versions.h"

namespace {
    constexpr float kSide = 30.0f, kUp = 20.0f; // the game's limits, degrees

    constexpr uint16_t kB = 0x4000, kR = 0x0010, kCUp = 0x0008, kCLeft = 0x0002, kCRight = 0x0001;

    struct Addresses {
        uint32_t camera;  // s32: which of the game's cameras the stage has; 2 follows Bomberman, 6 circles the stage's middle
        uint32_t vehicle; // s8: 0 on foot
        uint32_t level;   // s32
        uint32_t side, up; // f32: the turn, degrees; to the left and up are positive
    };
    // Europe has the USA version's.
    constexpr Addresses kUs{ 0x801765EC, 0x8016523E, 0x8016E428, 0x80177680, 0x801776A8 };
    constexpr Addresses kJp{ 0x801765E4, 0x80165238, 0x8016E420, 0x80177618, 0x80177620 };

    int32_t read32(uint8_t* rdram, uint32_t addr) { return *(int32_t*)&rdram[addr & 0x7FFFFF]; }
    int8_t read8(uint8_t* rdram, uint32_t addr) { return (int8_t)rdram[(addr & 0x7FFFFF) ^ 3]; }
    void writef(uint8_t* rdram, uint32_t addr, float v) { std::memcpy(&rdram[addr & 0x7FFFFF], &v, sizeof(v)); }

    // The levels where a boss is fought.
    bool is_boss(int32_t level) {
        switch (level) {
        case 15: case 87: case 88: case 89: case 79: // Nitros
        case 19: case 76:                            // Endol
        case 37: case 77:                            // Baruda
        case 57: case 80:                            // Bolban
        case 90: case 81:                            // Natia
        case 78:                                     // Cronus
        case 82: case 83: case 108:                  // Bagular
        case 85:                                     // Evil Bomber
            return true;
        default:
            return false;
        }
    }

    int64_t now_ns() {
        return std::chrono::steady_clock::now().time_since_epoch().count();
    }
    constexpr int64_t kSecond = std::chrono::steady_clock::period::den / std::chrono::steady_clock::period::num;

    // When the game last made a camera this can turn. While a stage is paused it makes none.
    std::atomic<int64_t> last_turnable = 0;
    bool turnable_now() {
        const int64_t last = last_turnable.load();
        return last != 0 && now_ns() - last < kSecond / 4;
    }
    bool in_use() {
        return bmh::config::get_free_camera() && turnable_now() && bmh::netplay::has_camera();
    }

    std::atomic<uint16_t> c_buttons = 0;  // held by player 1, from other than the right stick
    std::atomic<bool> center_button = false;

    std::mutex mutex; // the following
    float mouse_x = 0.0f, mouse_y = 0.0f; // moved since last taken, pixels
    float side = 0.0f, up = 0.0f;         // where the camera is turned to, degrees
    bool centering = false;
    int64_t last_advance = 0;
    bmh::inputrec::Extras received{};     // netplay: player 1's

    // Whether the Controls tab has it do something, other than the look around this takes the place of (by
    // default the right stick's click is C-Up).
    bool is_bound(int profile, const recompinput::InputField& field) {
        using recompinput::GameInput;
        if (profile < 0) {
            return false;
        }
        for (int input = 0; input < (int)GameInput::COUNT; input++) {
            if (input == (int)GameInput::C_UP || input == (int)GameInput::C_LEFT || input == (int)GameInput::C_RIGHT) {
                continue;
            }
            for (size_t i = 0; i < recompinput::num_bindings_per_input; i++) {
                const recompinput::InputField& bound = recompinput::profiles::get_input_binding(profile, (GameInput)input, i);
                if (bound.input_type == field.input_type && bound.input_id == field.input_id) {
                    return true;
                }
            }
        }
        return false;
    }

    bool held_and_free(int profile, const recompinput::InputField& field) {
        return recompinput::get_input_digital(0, field) && !is_bound(profile, field);
    }

    // For BMH_MOUSE_LOG.
    std::atomic<int32_t> seen_level = -1, seen_camera = -1, seen_vehicle = -1;
    std::atomic<uint32_t> motions = 0, motions_taken = 0;

#if !defined(__ANDROID__)
    bool mouse_in_use() {
        return bmh::config::get_free_camera_mouse_speed() > 0.0f && in_use();
    }

    int SDLCALL watch_events(void*, SDL_Event* event) {
        if (event->type == SDL_MOUSEMOTION) {
            motions++;
        }
        if (event->type == SDL_MOUSEMOTION && SDL_GetRelativeMouseMode() && !recompinput::game_input_disabled() && mouse_in_use()) {
            std::scoped_lock lock(mutex);
            motions_taken++;
            mouse_x += (float)event->motion.xrel;
            mouse_y += (float)event->motion.yrel;
        }
        return 0;
    }

    recompinput::GameMouse game_mouse() {
        return mouse_in_use() ? recompinput::GameMouse::Captured : recompinput::GameMouse::Default;
    }
#endif

    // Turns the camera by what player 1 has done since the last time. With the mutex held.
    void advance() {
        const int64_t now = now_ns();
        const float seconds = std::min((float)(now - last_advance) / (float)kSecond, 0.1f);
        last_advance = now;
        const float moved_x = mouse_x, moved_y = mouse_y;
        mouse_x = mouse_y = 0.0f;
        if (recompinput::game_input_disabled()) {
            return;
        }

        float x = 0.0f, y = 0.0f; // right and down
        recompinput::get_right_analog(0, &x, &y);
        // Finer near the middle. At 50 the game's own speed: 60 degrees a second to the sides, 30 up.
        const float stick = bmh::config::get_free_camera_stick_speed() / 50.0f * seconds;
        const float mouse = bmh::config::get_free_camera_mouse_speed() / 50.0f * 0.12f;
        // Right looks to the right: the camera itself goes round to the left. Down looks down, from higher up.
        float turn_x = x * std::fabs(x) * stick * 60.0f + moved_x * mouse;
        float turn_y = y * std::fabs(y) * stick * 30.0f + moved_y * mouse;
        if (bmh::config::get_free_camera_invert_x()) {
            turn_x = -turn_x;
        }
        if (bmh::config::get_free_camera_invert_y()) {
            turn_y = -turn_y;
        }
        // C buttons on something else, such as keys: each moves the camera itself its way, as in the game.
        const uint16_t c = c_buttons.load();
        turn_x += ((c & kCLeft ? 1.0f : 0.0f) - (c & kCRight ? 1.0f : 0.0f)) * stick * 60.0f;
        turn_y += (c & kCUp ? 1.0f : 0.0f) * stick * 30.0f;

        if (center_button.load()) {
            centering = true;
        }
        else if (turn_x != 0.0f || turn_y != 0.0f) {
            centering = false;
        }
        if (centering) {
            const float back = 180.0f * seconds;
            side -= std::clamp(side, -back, back);
            up -= std::clamp(up, -back, back);
            centering = side != 0.0f || up != 0.0f;
            return;
        }
        side = std::clamp(side + turn_x, -kSide, kSide);
        up = std::clamp(up + turn_y, 0.0f, kUp);
    }

    void center() {
        std::scoped_lock lock(mutex);
        side = up = mouse_x = mouse_y = 0.0f;
        centering = false;
    }
}

void bmh::free_camera::init() {
#if !defined(__ANDROID__)
    SDL_AddEventWatch(watch_events, nullptr);
    recompinput::set_game_mouse_callback(game_mouse);
#endif
}

void bmh::free_camera::log_mouse() {
#if !defined(__ANDROID__)
    static std::FILE* file = [] {
        const char* path = std::getenv("BMH_MOUSE_LOG");
        return path != nullptr ? std::fopen(path, "w") : nullptr;
    }();
    if (file == nullptr) {
        return;
    }
    const int64_t last = last_turnable.load();
    char now[320];
    int length = std::snprintf(now, sizeof(now),
        "free camera %d, mouse speed %.0f, level %d camera %d vehicle %d, turnable %d, has camera %d, menu %d | held %d, keyboard focus %d, mouse focus %d, cursor %d",
        bmh::config::get_free_camera(), bmh::config::get_free_camera_mouse_speed(), seen_level.load(), seen_camera.load(),
        seen_vehicle.load(), turnable_now(), bmh::netplay::has_camera(), recompinput::game_input_disabled(),
        SDL_GetRelativeMouseMode() == SDL_TRUE, SDL_GetKeyboardFocus() != nullptr, SDL_GetMouseFocus() != nullptr,
        SDL_ShowCursor(SDL_QUERY));
#if defined(_WIN32)
    RECT clip{};
    GetClipCursor(&clip);
    CURSORINFO cursor{};
    cursor.cbSize = sizeof(cursor);
    GetCursorInfo(&cursor);
    UINT devices = 0;
    GetRegisteredRawInputDevices(nullptr, &devices, sizeof(RAWINPUTDEVICE));
    std::snprintf(now + length, sizeof(now) - length, ", clip %ldx%ld, pointer shown %lu, raw devices %u, touch %d",
        clip.right - clip.left, clip.bottom - clip.top, cursor.flags, devices, SDL_GetNumTouchDevices());
#else
    (void)length;
#endif
    static char before[320] = "";
    static int64_t written = 0;
    if (std::strcmp(now, before) != 0 || now_ns() - written > kSecond) {
        int x = 0, y = 0;
        SDL_GetGlobalMouseState(&x, &y);
        std::fprintf(file, "%.2f %s | %u moves, %u used, at %d,%d, last turnable %.2f s ago\n", SDL_GetTicks() / 1000.0, now,
            motions.exchange(0), motions_taken.exchange(0), x, y, last == 0 ? -1.0 : (double)(now_ns() - last) / (double)kSecond);
        std::fflush(file);
        std::memcpy(before, now, sizeof(before));
        written = now_ns();
    }
#endif
}

void bmh::free_camera::before_read() {
    recompinput::set_right_analog_suppressed(in_use());
}

void bmh::free_camera::after_read(uint16_t* buttons) {
    recompinput::set_right_analog_suppressed(false);
    bool center = in_use() && !recompinput::game_input_disabled() &&
        held_and_free(recompinput::profiles::get_sp_controller_profile_index(),
            recompinput::InputField::controller_digital(SDL_CONTROLLER_BUTTON_RIGHTSTICK));
#if !defined(__ANDROID__)
    // The mouse's buttons, unless the Controls tab has them do something else.
    if (mouse_in_use() && !recompinput::game_input_disabled()) {
        const int keyboard = recompinput::profiles::get_sp_keyboard_profile_index();
        auto held = [&](uint8_t button) {
            return held_and_free(keyboard, { recompinput::InputType::Mouse, button });
        };
        if (held(SDL_BUTTON_LEFT)) {
            *buttons |= kB;
        }
        if (held(SDL_BUTTON_RIGHT)) {
            *buttons |= kR;
        }
        center |= held(SDL_BUTTON_MIDDLE);
    }
#endif
    center_button.store(center);
    c_buttons.store(center ? 0 : *buttons & (kCUp | kCLeft | kCRight));
}

void bmh::free_camera::send(inputrec::Extras& extras, bool turning) {
    if (!in_use()) {
        return;
    }
    std::scoped_lock lock(mutex);
    if (turning) {
        advance();
    }
    extras.flags |= inputrec::kFreeCamera;
    extras.yaw = side / kSide;
    extras.pitch = up / kUp;
}

void bmh::free_camera::receive(const inputrec::Extras& extras) {
    std::scoped_lock lock(mutex);
    received = extras;
}

extern "C" void bmh_free_camera(uint8_t* rdram) {
    const Addresses& at = bmh::running_version() == bmh::Version::JP ? kJp : kUs;
    const int32_t level = read32(rdram, at.level);
    // 6 is for the bosses, and Spiral Tower.
    const int32_t camera = read32(rdram, at.camera);
    const bool turnable = (camera == 2 || camera == 6) && read8(rdram, at.vehicle) == 0 && !is_boss(level);
    seen_level.store(level);
    seen_camera.store(read32(rdram, at.camera));
    seen_vehicle.store(read8(rdram, at.vehicle));
    if (bmh::debug_log_enabled()) {
        static int32_t logged = -1;
        if (logged != level) {
            logged = level;
            std::printf("[BMH CAMERA] level %d: camera %d, vehicle %d%s\n", level, read32(rdram, at.camera),
                read8(rdram, at.vehicle), turnable ? ", can be turned" : "");
        }
    }
    if (!turnable) {
        last_turnable.store(0);
        center();
        return;
    }
    last_turnable.store(now_ns());

    float to_side, to_up;
    if (bmh::netplay::active()) {
        std::scoped_lock lock(mutex);
        if (!(received.flags & bmh::inputrec::kFreeCamera)) {
            return; // the game's own look around
        }
        to_side = std::clamp(received.yaw, -1.0f, 1.0f) * kSide;
        to_up = std::clamp(received.pitch, 0.0f, 1.0f) * kUp;
    }
    else {
        if (!bmh::config::get_free_camera()) {
            center();
            return;
        }
        std::scoped_lock lock(mutex);
        advance();
        to_side = side;
        to_up = up;
    }
    writef(rdram, at.side, to_side);
    writef(rdram, at.up, to_up);
}

extern "C" void bmh_free_camera_reset(void) {
    center();
}
