// Music Volume and Sound Effects Volume on the Sound tab.
//
// The game plays its music on libultra's sequence player and its sound
// effects on the sound player. Hooks at the start of alSeqpSetVol (the
// music's volume) and alSndpSetVol (each sound effect's) scale the volume
// the game asks for (bmh.<version>.toml, "Sound volumes"). The sequence
// player keeps its volume, so a change of Music Volume sets it again, from
// the frame hook, with the volume the game last asked for.
//
// Netplay: the volumes live in the audio heap, which the sync check leaves
// out (src/game/sync_test.cpp), so two players can set them differently.
#include "bmh_config.h"
#include "bmh_debug_log.h"
#include "bmh_recomp_hooks.h"
#include "bmh_versions.h"

#include <atomic>
#include <cstdio>

#include "recompui/config.h"

extern "C" void us_alSeqpSetVol(uint8_t* rdram, recomp_context* ctx);
extern "C" void jp_alSeqpSetVol(uint8_t* rdram, recomp_context* ctx);
extern "C" void eu_alSeqpSetVol(uint8_t* rdram, recomp_context* ctx);

namespace {
    const std::string music_id = "music_volume";
    const std::string effects_id = "sound_effects_volume";
    std::atomic<bool> options_added{ false };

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

extern "C" uint32_t bmh_effects_volume(uint32_t volume) {
    return (uint32_t)(int32_t)scaled((int16_t)volume, percent(effects_id));
}

// Each frame (bmh_frame_swap): Music Volume changed since the music's volume
// was last set sets it again.
void bmh::config::update_sound_volumes(uint8_t* rdram, recomp_context* ctx) {
    if (music_player == 0 || percent(music_id) == music_percent_applied) {
        return;
    }
    // A copy: the frame hook's registers are the game's.
    recomp_context call = *ctx;
    call.r4 = (gpr)(int32_t)music_player;
    call.r5 = (gpr)music_volume;
    reapplying = true;
    switch (bmh::running_version()) {
        case bmh::Version::US: us_alSeqpSetVol(rdram, &call); break;
        case bmh::Version::JP: jp_alSeqpSetVol(rdram, &call); break;
        case bmh::Version::EU: eu_alSeqpSetVol(rdram, &call); break;
        default: break;
    }
    reapplying = false;
}
