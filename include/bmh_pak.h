#ifndef __BMH_PAK_H__
#define __BMH_PAK_H__

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Netplay's save (src/main/session_save.cpp): every PC in a session plays on
// the host's save file (the game's EEPROM), which netplay.cpp sends to the
// joiner in chunks (the code calls it a pak, as Controller Paks once were).
namespace bmh::pak {
    constexpr size_t kImageSize = 0x200; // EEPROM 4 Kbit

    // The game the launcher starts: its save file is <app folder>/saves/<id>.bin.
    void set_game_id(const std::string& id);
    // This PC's save (all zeroes if it has none yet), for the host to send.
    bool read_own(std::vector<uint8_t>& image);
    bool valid_image(const std::vector<uint8_t>& image);
    // Blanks each file (or the global block) that isn't one the game would
    // write: wrong tag or checksum, half written, or a value out of the
    // game's range. Returns how many were blanked.
    int sanitize(std::vector<uint8_t>& image);
    // The session starts: the game gets port 0's (the host's) save; only
    // the host's game writes it back to its file.
    void begin_session(const std::array<std::vector<uint8_t>, 4>& images, int local_port);
}

#endif
