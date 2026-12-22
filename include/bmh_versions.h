#pragma once
// The game's versions. Each has its own recompiled code
// (RecompiledFuncs/<version>/, from bmh.<version>.toml), compiled with
// recomp_entrypoint renamed to bmh_<version>_entrypoint (CMakeLists.txt) so
// they can share one program.
#include <cstdint>

#include "recomp.h"

extern "C" void bmh_us_entrypoint(uint8_t* rdram, recomp_context* ctx);
extern "C" void bmh_jp_entrypoint(uint8_t* rdram, recomp_context* ctx);

namespace bmh {
    enum class Version { None, US, JP };

    // The version that is running (set when the game starts).
    Version running_version();

    // GameEntry::register_code (lib-patches/N64ModernRuntime/0003): makes the
    // version's code sections the runtime's (src/main/register_overlays.cpp).
    namespace us { void register_code(); }
    namespace jp { void register_code(); }

    // GameEntry::on_init_callback, once the version's code is set up.
    void on_game_init(uint8_t* rdram, recomp_context* ctx);
}
