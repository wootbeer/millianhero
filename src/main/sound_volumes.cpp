// Music Volume and Sound Effects Volume on the Sound tab.
//
// The game plays its music on libultra's sequence player and its sound
// effects on the sound player. Hooks at the start of alSeqpSetVol (the
// music's volume) and alSndpSetVol (each sound effect's) scale the volume
// the game asks for (bmh.<version>.toml, "Sound volumes"). The sequence
// player keeps its volume, so a change of Music Volume sets it again, from
// the frame hook, with the volume the game last asked for.
//
// Even Out Repeated Sounds: the game starts one copy of a sound for each gem
// or explosion, up to four at once. Copies that start together add up to one
// four times as loud (12 dB), often more than the N64's own mixer can hold.
// Each further copy gets quieter here, so that four are less than twice as
// loud as one.
//
// Netplay: the volumes live in the audio heap, which the sync check leaves
// out (src/game/sync_test.cpp), so two players can set them differently.
#include "bmh_config.h"
#include "bmh_context.h"
#include "bmh_debug_log.h"
#include "bmh_recomp_hooks.h"
#include "bmh_versions.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>

#include "recomp.h"
#include "recompui/config.h"

extern "C" void us_alSeqpSetVol(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_alSeqpSetVol(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_alSeqpSetVol(uint8_t* rdram, recomp_context* ctx);

namespace {
    const std::string music_id = "music_volume";
    const std::string effects_id = "sound_effects_volume";
    const std::string even_id = "even_repeated_sounds";
    std::atomic<bool> options_added{ false };

    // libultra's sound player and its sounds, the same in every version.
    constexpr uint32_t kTarget = 0x3C, kSounds = 0x40, kSoundCount = 0x44;
    constexpr uint32_t kSoundSize = 0x30, kSound = 0x1C, kState = 0x28; // state 0: not playing yet

    // What each of the player's sounds was started with.
    struct Started {
        uint32_t sound = 0;
        double at = -1e9;  // milliseconds
        float volume = 0;  // as asked for
        float gain = 1;
    };
    std::array<Started, 64> started;

    // The gain for the player's current sound, picked as it starts.
    float even_gain(uint8_t* rdram, uint32_t player, float volume) {
        auto word = [rdram](uint32_t address) { return (uint32_t)MEM_W(0, (gpr)(int32_t)address); };
        const uint32_t slot = word(player + kTarget);
        if (slot >= started.size() || slot >= word(player + kSoundCount)) {
            return 1;
        }
        const uint32_t state = word(player + kSounds) + slot * kSoundSize;
        const uint32_t sound = word(state + kSound);
        const double now = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
        Started& mine = started[slot];
        const bool starts = mine.sound != sound || (word(state + kState) == 0 && now - mine.at > 50);
        if (!starts) {
            return mine.gain;
        }
        // How loud the copies just before it are, next to this one.
        constexpr double together = 300;
        float before = 0;
        for (const Started& other : started) {
            if (&other != &mine && other.sound == sound && now - other.at < together) {
                before += other.volume * other.gain * (float)(1 - (now - other.at) / together);
            }
        }
        before = volume > 0 ? before / volume : 0;
        constexpr float grows = 0.4f; // n copies together are n to this times as loud
        const float all = std::pow(std::pow(before, 1 / grows) + 1, grows);
        mine = { sound, now, volume, std::clamp(all - before, 0.05f, 1.0f) };
        if (bmh::debug_log_enabled() && before > 0) {
            std::fprintf(stderr, "[BMH SOUND] repeated sound %08X at %.0f%%\n", sound, mine.gain * 100);
        }
        return mine.gain;
    }

    // The music's sequence player and the volume the game last gave it.
    uint32_t music_player = 0;
    int16_t music_volume = 0;
    double music_percent_applied = 100.0;
    bool reapplying = false;

    double percent(const std::string& id) {
        if (!options_added.load()) {
            return 100.0;
        }
        return std::get<double>(recompui::config::get_sound_config().get_option_value(id));
    }

    int16_t scaled(int16_t volume, double pct) {
        if (pct >= 100.0) {
            return volume;
        }
        if (pct <= 0.0 || volume <= 0) {
            return 0;
        }
        return (int16_t)(volume * (pct / 100.0));
    }
}

void bmh::config::add_sound_volume_options(recomp::config::Config& sound) {
    sound.add_percent_number_option(music_id, "Music Volume", "Controls the volume of the music.", 100.0);
    sound.add_percent_number_option(effects_id, "Sound Effects Volume",
        "Controls the volume of the sound effects and voices.", 100.0);
    sound.add_bool_option(even_id, "Even Out Repeated Sounds",
        "Keeps many of the same sound at once, like a handful of gems or a chain of explosions, from "
        "getting much louder than one. Off is how the N64 plays them.", true);
    options_added = true;
}

extern "C" uint32_t bmh_music_volume(uint8_t* rdram, uint32_t player, uint32_t volume) {
    (void)rdram;
    const int16_t asked = (int16_t)volume;
    if (!reapplying) {
        music_player = player;
        music_volume = asked;
    }
    music_percent_applied = percent(music_id);
    const int16_t ret = scaled(asked, music_percent_applied);
    if (bmh::debug_log_enabled()) {
        std::fprintf(stderr, "[BMH SOUND] music volume %d at %.0f%%: %d%s\n", asked, music_percent_applied, ret,
            reapplying ? " (Music Volume changed)" : "");
    }
    return (uint32_t)(int32_t)ret;
}

extern "C" uint32_t bmh_effects_volume(uint8_t* rdram, uint32_t player, uint32_t volume) {
    if (options_added.load() && std::get<bool>(recompui::config::get_sound_config().get_option_value(even_id))) {
        const float asked = (float)std::max<int16_t>((int16_t)volume, 0);
        volume = (uint32_t)(asked * even_gain(rdram, player, asked));
    }
    return (uint32_t)(int32_t)scaled((int16_t)volume, percent(effects_id));
}

// Each frame (bmh_frame_swap): Music Volume changed since the music's volume
// was last set sets it again.
void bmh::config::update_sound_volumes(uint8_t* rdram, recomp_context* ctx) {
    if (music_player == 0 || percent(music_id) == music_percent_applied) {
        return;
    }
    // A copy: the frame hook's registers are the game's.
    bmh::CallContext call(*ctx);
    call->r4 = (gpr)(int32_t)music_player;
    call->r5 = (gpr)music_volume;
    reapplying = true;
    switch (bmh::running_version()) {
        case bmh::Version::US: us_alSeqpSetVol(rdram, &call); break;
        case bmh::Version::JP: jp_alSeqpSetVol(rdram, &call); break;
        case bmh::Version::EU: eu_alSeqpSetVol(rdram, &call); break;
        default: break;
    }
    reapplying = false;
}
