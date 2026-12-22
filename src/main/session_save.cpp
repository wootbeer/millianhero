// Netplay's save: see include/bmh_pak.h.
#include "bmh_pak.h"

#include <filesystem>
#include <fstream>

#include "util/file.h"
#include "ultramodern/ultramodern.hpp"

namespace {
    std::string game_id;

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

void bmh::pak::begin_session(const std::array<std::vector<uint8_t>, 4>& images, int local_port) {
    std::vector<char> save(kImageSize, 0);
    if (images[0].size() == kImageSize) {
        std::copy(images[0].begin(), images[0].end(), save.begin());
    }
    ultramodern::set_session_save(save, local_port == 0);
}
