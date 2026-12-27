// Registers a version's N64Recomp section table
// (RecompiledFuncs/<version>/recomp_overlays.inl) with librecomp, which
// indirect calls (function pointers, jump tables) and segment loads look
// functions up in. Only the running version's: the versions' tables cover the
// same ROM addresses with different code. Each table is included in a
// namespace of its own, since every version's has the same names.
#include <cstddef>

#include "librecomp/overlays.hpp"
#include "ultramodern/ultramodern.hpp"

#include "bmh_versions.h"

void bmh_install_crash_handler(const SectionTableEntry* sections, size_t num_sections);

namespace {
    bmh::Version current = bmh::Version::None;

    template <size_t N, size_t M>
    void register_table(SectionTableEntry (&sections)[N], size_t total, int (&by_index)[M]) {
        recomp::overlays::overlay_section_table_data_t data{
            .code_sections = sections,
            .num_code_sections = N,
            .total_num_sections = total,
        };
        recomp::overlays::overlays_by_index_t overlays{
            .table = by_index,
            .len = M,
        };
        recomp::overlays::register_overlays(data, overlays);
        // Crash reports name the faulting game function (src/main/crash_handler.cpp).
        bmh_install_crash_handler(sections, N);
    }
}

bmh::Version bmh::running_version() {
    return current;
}

#if defined(BMH_HAS_US)
// The generated entry point is built as bmh_us_entrypoint (CMakeLists.txt).
#define recomp_entrypoint bmh_us_entrypoint
namespace bmh::us {
#include "../../RecompiledFuncs/us/recomp_overlays.inl"
    void register_code() {
        current = Version::US;
        register_table(section_table, num_sections, overlay_sections_by_index);
    }
}
#undef recomp_entrypoint
#else
void bmh::us::register_code() {}
#endif

#if defined(BMH_HAS_JP)
// The generated entry point is built as bmh_jp_entrypoint (CMakeLists.txt).
#define recomp_entrypoint bmh_jp_entrypoint
namespace bmh::jp {
#include "../../RecompiledFuncs/jp/recomp_overlays.inl"
    void register_code() {
        current = Version::JP;
        register_table(section_table, num_sections, overlay_sections_by_index);
    }
}
#undef recomp_entrypoint
#else
void bmh::jp::register_code() {}
#endif

#if defined(BMH_HAS_EU)
// The generated entry point is built as bmh_eu_entrypoint (CMakeLists.txt).
#define recomp_entrypoint bmh_eu_entrypoint
namespace bmh::eu {
#include "../../RecompiledFuncs/eu/recomp_overlays.inl"
    void register_code() {
        current = Version::EU;
        // As on its 50 Hz TVs: an update of the game every second retrace, with nothing in it to
        // make up for the difference, so it plays 5/6 as fast as the others.
        ultramodern::set_vi_rate(50);
        register_table(section_table, num_sections, overlay_sections_by_index);
    }
}
#undef recomp_entrypoint
#else
void bmh::eu::register_code() {}
#endif
