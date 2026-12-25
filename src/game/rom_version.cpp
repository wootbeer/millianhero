// Other dumps of the supported versions. A ROM whose hash isn't one of
// supported_games (src/main/main.cpp) is still accepted for a version when its
// header is that version's release (game code, revision and the header's own
// checksums of the boot code, which cover the code the recompiled build
// replaces): trimmed, padded or re-headered dumps of the same release.
#include <cstdint>
#include <string>
#include <vector>

#include "librecomp/game.hpp"

namespace {
    struct Release {
        const char8_t* game_id;
        char game_code[5];
        uint8_t revision;
        uint32_t crc1, crc2;
    };

    // syms/rom_info.md
    constexpr Release releases[] = {
        { u8"bmh.n64.us.1.0", "NBDE", 0, 0x4446FDD6, 0xE3788208 },
        { u8"bmh.n64.jp.1.0", "NBDJ", 0, 0x67FF12CC, 0x76BF0212 },
        { u8"bmh.n64.eu.1.0", "NBDP", 0, 0xD85C4E29, 0x88E276AF },
    };

    uint32_t read_be32(const std::vector<uint8_t>& rom, size_t offset) {
        return (uint32_t)rom[offset] << 24 | (uint32_t)rom[offset + 1] << 16 | (uint32_t)rom[offset + 2] << 8 | rom[offset + 3];
    }
}

bool bmh_rom_check(const recomp::GameEntry& game, const std::vector<uint8_t>& rom) {
    if (rom.size() < 0x200000) {
        return false;
    }
    for (const Release& r : releases) {
        if (game.game_id != r.game_id) {
            continue;
        }
        return std::string(reinterpret_cast<const char*>(rom.data()) + 0x3B, 4) == r.game_code
            && rom[0x3F] == r.revision
            && read_be32(rom, 0x10) == r.crc1
            && read_be32(rom, 0x14) == r.crc2;
    }
    return false;
}
