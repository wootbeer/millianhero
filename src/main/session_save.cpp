// Netplay's save: see include/bmh_pak.h.
#include "bmh_pak.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "util/file.h"
#include "ultramodern/ultramodern.hpp"

namespace {
    std::string game_id;

    // The save's layout (the game's EEPROM code, func_80024C10 to
    // func_80025A1C in the boot segment): four files of 0x78 bytes, then a
    // global block of 0x20. Each block has "BOMHERO" at magic_at, a byte sum
    // of the bytes before sum_at stored at sum_at, and a flag right after it
    // that's set while the block is being written.
    constexpr size_t kFileSize = 0x78, kFiles = 4, kGlobalAt = kFiles * kFileSize, kGlobalSize = 0x20;
    constexpr uint8_t kMagic[7] = { 'B', 'O', 'M', 'H', 'E', 'R', 'O' };

    bool block_sound(const uint8_t* b, size_t magic_at, size_t sum_at) {
        if (std::memcmp(b + magic_at, kMagic, sizeof(kMagic)) != 0 || b[sum_at + 1] != 0) {
            return false;
        }
        uint8_t sum = 0;
        for (size_t i = 0; i < sum_at; i++) {
            sum = (uint8_t)(sum + b[i]);
        }
        return sum == b[sum_at];
    }

    // A file as the game itself would accept it (func_80025A1C's checks),
    // and the upper half of each stage byte too, which the game's check
    // meant to test and doesn't (it shifts the low half).
    bool file_sound(const uint8_t* f) {
        if (!block_sound(f, 0x68, 0x6F)) {
            return false;
        }
        for (size_t i = 0; i < 0x3F; i++) {
            if ((f[i] & 0xF) >= 7 || (f[i] >> 4) >= 7) {
                return false;
            }
        }
        if (f[0x40] >= 6 && f[0x40] != 0xFF) {
            return false;
        }
        const struct { size_t at; uint8_t below; } limits[] = {
            { 0x41, 3 }, { 0x42, 7 }, { 0x43, 3 }, { 0x4B, 100 }, { 0x4C, 9 },
            { 0x4D, 9 }, { 0x4E, 4 }, { 0x4F, 4 }, { 0x50, 200 },
        };
        for (const auto& l : limits) {
            if (f[l.at] >= l.below) {
                return false;
            }
        }
        return true;
    }

    bool all_zero(const uint8_t* b, size_t size) {
        for (size_t i = 0; i < size; i++) {
            if (b[i] != 0) {
                return false;
            }
        }
        return true;
    }

    bool read_file(const std::filesystem::path& path, std::vector<uint8_t>& image) {
        std::ifstream file(path, std::ios::binary);
        if (!file.good()) {
            return false;
        }
        file.read(reinterpret_cast<char*>(image.data()), (std::streamsize)image.size());
        return true;
    }
}

void bmh::pak::set_game_id(const std::string& id) {
    game_id = id;
}

bool bmh::pak::read_own(std::vector<uint8_t>& image) {
    image.assign(kImageSize, 0);
    if (game_id.empty()) {
        return false; // which game isn't known: no save to send (never an empty one in its place)
    }
    const std::filesystem::path saves = recompui::file::get_app_folder_path() / "saves";
    const std::filesystem::path path = saves / (game_id + ".bin");
    if (!read_file(path, image)) {
        image.assign(kImageSize, 0);
        std::filesystem::path backup = path;
        backup += ".bak";
        if (!read_file(backup, image)) {
            image.assign(kImageSize, 0);
        }
    }
    return true;
}

bool bmh::pak::valid_image(const std::vector<uint8_t>& image) {
    return image.size() == kImageSize;
}

int bmh::pak::sanitize(std::vector<uint8_t>& image) {
    image.resize(kImageSize, 0);
    int cleared = 0;
    for (size_t file = 0; file < kFiles; file++) {
        uint8_t* f = image.data() + file * kFileSize;
        if (!all_zero(f, kFileSize) && !file_sound(f)) {
            std::memset(f, 0, kFileSize);
            cleared++;
        }
    }
    uint8_t* g = image.data() + kGlobalAt;
    if (!all_zero(g, kGlobalSize) && !block_sound(g, 0x10, 0x17)) {
        std::memset(g, 0, kGlobalSize);
        cleared++;
    }
    return cleared;
}

void bmh::pak::begin_session(const std::array<std::vector<uint8_t>, 4>& images, int local_port) {
    // Whoever sent it, only a save shaped like the game's own is played:
    // a file (or the global block) that isn't is blanked, as the game shows
    // an empty file. The host's game does the same with the same bytes, so
    // the two stay alike.
    std::vector<uint8_t> image = images[0].size() == kImageSize ? images[0] : std::vector<uint8_t>(kImageSize, 0);
    const int cleared = sanitize(image);
    if (cleared > 0) {
        std::fprintf(stderr, "[NET] the host's save had %d damaged or unknown block%s: blanked for this session%s\n", cleared,
            cleared == 1 ? "" : "s", local_port == 0 ? " (the save file is left alone)" : "");
    }
    std::vector<char> save(image.begin(), image.end());
    // Only the host's game writes its file, and not if blanking changed it
    // (the file keeps what it had).
    ultramodern::set_session_save(save, local_port == 0 && cleared == 0);
}
