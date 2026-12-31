// Headphones, Echo, Deep Bass and Night Mode on the Sound tab: changes to the
// finished stereo sound, music and sound effects together, on its way to the
// speakers (queue_samples in src/main/main.cpp). With all of them off the
// sound isn't touched. Main Volume comes after, so Night Mode doesn't undo it.
//
// Netplay: only what this PC plays; the game never sees it.
#include "bmh_config.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>

#include "recompui/config.h"

namespace {
    const std::string headphones_id = "headphones";
    const std::string echo_id = "echo";
    const std::string bass_id = "deep_bass";
    const std::string night_id = "night_mode";
    std::atomic<bool> options_added{ false };

    const std::vector<recomp::config::ConfigOptionEnumOption> strengths = {
        {0, "Off", "Off"},
        {1, "Low", "Low"},
        {2, "High", "High"},
    };

    constexpr float pi = 3.14159265f;
    constexpr float tiny = 1e-20f; // keeps the filters out of denormals, which are slow

    uint32_t strength(const std::string& id) {
        return std::min(std::get<uint32_t>(recompui::config::get_sound_config().get_option_value(id)), 2u);
    }

    bool on(const std::string& id) {
        return std::get<bool>(recompui::config::get_sound_config().get_option_value(id));
    }

    // Headphones: each side is heard by the far ear too, later and duller, as
    // from a pair of speakers (the head shadow is Brown and Duda's), and what
    // differs between the sides is a little louder. What both sides share, in
    // the middle, stays exactly as it is.
    struct Headphones {
        std::array<float, 128> past{};
        uint32_t at = 0;
        float near_x = 0, near_y = 0, far_x = 0, far_y = 0;

        void run(float* s, size_t frames, float rate) {
            const float angle = 50.0f * pi / 180.0f;
            const float t = 7840.0f / rate;
            const float a1 = (t - 2.0f) / (2.0f + t);
            // How much of the treble reaches each ear; 0 is straight into it.
            auto high = [](float to_ear) { return 1.05f + 0.95f * std::cos(std::min(to_ear / (150.0f * pi / 180.0f), 1.0f) * pi); };
            const float near_high = high(pi / 2 - angle), far_high = high(pi / 2 + angle);
            const float near_b0 = (2 * near_high + t) / (2 + t), near_b1 = (t - 2 * near_high) / (2 + t);
            const float far_b0 = (2 * far_high + t) / (2 + t), far_b1 = (t - 2 * far_high) / (2 + t);
            const float later = std::min(0.0875f / 343.0f * (angle + std::sin(angle)) * rate, 120.0f);
            const uint32_t whole = (uint32_t)later;
            const float part = later - (float)whole;
            for (size_t i = 0; i < frames; i++, s += 2) {
                const float middle = (s[0] + s[1]) * 0.5f, side = (s[0] - s[1]) * 0.5f + tiny;
                past[at & 127] = side;
                const float delayed = past[(at - whole) & 127] * (1 - part) + past[(at - whole - 1) & 127] * part;
                at++;
                const float near_ear = near_b0 * side + near_b1 * near_x - a1 * near_y;
                near_x = side;
                near_y = near_ear;
                const float far_ear = far_b0 * delayed + far_b1 * far_x - a1 * far_y;
                far_x = delayed;
                far_y = far_ear;
                const float wide = side * 0.5f + (near_ear - far_ear) * 0.6f;
                s[0] = middle + wide;
                s[1] = middle - wide;
            }
        }
    };

    // Echo: a room, eight delay lines feeding each other.
    struct Echo {
        static constexpr uint32_t lines = 8, length = 4096;
        float line[lines][length]{};
        float low[lines]{};
        uint32_t at = 0;

        void run(float* s, size_t frames, float rate, float loud) {
            static constexpr int longs[lines] = { 1031, 1327, 1523, 1871, 2053, 2311, 2647, 2963 }; // at 44100 Hz
            static constexpr int side_of[lines] = { 0, 1, 1, 0, 0, 1, 1, 0 };
            constexpr float seconds = 1.1f, bright = 0.45f;
            uint32_t delay[lines];
            float back[lines];
            for (uint32_t k = 0; k < lines; k++) {
                delay[k] = std::clamp((uint32_t)((float)longs[k] * rate / 44100.0f), 1u, length - 1);
                back[k] = std::pow(10.0f, -3.0f * (float)delay[k] / rate / seconds);
            }
            for (size_t i = 0; i < frames; i++, s += 2, at++) {
                const float in = (s[0] + s[1]) * 0.5f;
                float out[lines], sum = 0;
                for (uint32_t k = 0; k < lines; k++) {
                    low[k] += (line[k][(at - delay[k]) & (length - 1)] - low[k]) * bright;
                    out[k] = low[k] * back[k];
                    sum += out[k];
                }
                for (uint32_t k = 0; k < lines; k++) {
                    line[k][at & (length - 1)] = out[k] - sum * (2.0f / lines) + ((k & 1) ? -in : in) + tiny;
                    s[side_of[k]] += out[k] * loud;
                }
            }
        }
    };

    // Deep Bass: a little more around 80 Hz, the body of drums and bass lines.
    // An octave lower, where a subwoofer takes over, almost none: the game's
    // music is strong there already, and any more of it booms.
    struct Bass {
        float low[2]{}, band[2]{};

        void run(float* s, size_t frames, float rate, float more) {
            constexpr float narrow = 1 / 1.2f;
            const float g = std::tan(pi * 80.0f / rate);
            const float a = 1 / (1 + g * (g + narrow));
            for (size_t i = 0; i < frames; i++, s += 2) {
                for (int c = 0; c < 2; c++) {
                    const float middle = a * (band[c] + g * (s[c] - low[c])) + tiny;
                    const float under = low[c] + g * middle;
                    band[c] = 2 * middle - band[c];
                    low[c] = 2 * under - low[c];
                    s[c] += middle * narrow * more;
                }
            }
        }
    };

    // Night Mode (quiet sounds louder, loud ones quieter), and a limiter for
    // everything here that adds sound: a little before a peak all of it gets
    // quieter, and slowly louder again, so nothing is cut off.
    struct Finish {
        static constexpr uint32_t ahead = 128;
        float waiting[ahead][2]{};
        uint32_t at = 0;
        float level = 1, target = 1, step = 0, loud = 0.25f, evened = 1;
        uint32_t hold = 0;

        void run(float* s, size_t frames, bool night) {
            constexpr float most = 0.98f;
            for (size_t i = 0; i < frames; i++, s += 2) {
                const float peak = std::max(std::fabs(s[0]), std::fabs(s[1]));
                float even = 1;
                if (night) {
                    loud += (peak - loud) * (peak > loud ? 0.002f : 0.00004f);
                    even = std::clamp(std::pow(std::max(loud, 0.004f) / 0.25f, -0.5f), 0.4f, 3.0f);
                }
                evened += (even - evened) * 0.002f;
                const float want = peak * evened > most ? most / (peak * evened) : 1;
                if (want < target) { // there by the time that sample comes out
                    target = want;
                    step = std::max(step, (level - target) / (float)(ahead - 1));
                }
                if (want <= target + (1 - target) * 0.03f) { // almost as loud: it mustn't rise before that is out either
                    hold = ahead + 1;
                }
                if (hold > 0) {
                    hold--;
                }
                else {
                    target += (1 - target) * 0.0002f;
                    step = 0;
                }
                level = level > target ? std::max(target, level - step) : target;
                float* slot = waiting[at];
                for (int c = 0; c < 2; c++) {
                    const float out = std::clamp(slot[c] * level, -1.0f, 1.0f);
                    slot[c] = s[c] * evened;
                    s[c] = out;
                }
                at = (at + 1) % ahead;
            }
        }
    };

    struct Chain {
        Headphones headphones;
        Echo echo;
        Bass bass;
        Finish finish;
        bool headphones_on = false, echo_on = false, bass_on = false, running = false;
    };
    Chain chain;

    // One that was just turned on starts from silence, not from what it last heard.
    template <typename T>
    void start(T& effect, bool& was, bool is) {
        if (is && !was) {
            effect = T{};
        }
        was = is;
    }
}

void bmh::config::add_sound_effect_options(recomp::config::Config& sound) {
    sound.add_bool_option(headphones_id, "Headphones",
        "For playing with headphones: sounds at the sides seem to come from around you instead of from one ear.");
    sound.add_enum_option(echo_id, "Echo", "Adds the echo of a large room to the music and sounds.", strengths, 0);
    sound.add_enum_option(bass_id, "Deep Bass", "Makes the bass a little louder.", strengths, 0);
    sound.add_bool_option(night_id, "Night Mode",
        "Makes quiet sounds louder and loud ones quieter, to play at a low volume.");
    options_added = true;
    recompui::config::set_option_order(recompui::config::sound::id, {
        recompui::config::sound::options::main_volume, "music_volume", "sound_effects_volume",
        "even_repeated_sounds", headphones_id, night_id, bass_id, echo_id,
    });
}

// samples: left and right in turn, 1.0 the loudest. From the audio thread.
void bmh::config::apply_sound_effects(float* samples, size_t frames, uint32_t rate) {
    if (!options_added.load() || rate == 0) {
        return;
    }
    static constexpr float echo_loud[3] = { 0, 0.10f, 0.20f };
    static constexpr float bass_more[3] = { 0, 0.06f, 0.19f }; // 0.5 and 1.5 dB
    const bool headphones = on(headphones_id), night = on(night_id);
    const uint32_t echo = strength(echo_id), bass = strength(bass_id);

    start(chain.headphones, chain.headphones_on, headphones);
    start(chain.echo, chain.echo_on, echo != 0);
    start(chain.bass, chain.bass_on, bass != 0);
    start(chain.finish, chain.running, headphones || echo != 0 || bass != 0 || night);
    if (!chain.running) {
        return;
    }
    if (headphones) {
        chain.headphones.run(samples, frames, (float)rate);
    }
    if (echo != 0) {
        chain.echo.run(samples, frames, (float)rate, echo_loud[echo]);
    }
    if (bass != 0) {
        chain.bass.run(samples, frames, (float)rate, bass_more[bass]);
    }
    chain.finish.run(samples, frames, night);
}
