#ifndef __BMH_TEXTURE_PACKS_H__
#define __BMH_TEXTURE_PACKS_H__

#include <cstdint>
#include <filesystem>
#include <string>

// Installing Rice Video texture packs from a .zip (src/main/texture_pack_installer.cpp): the
// Graphics tab's Install Pack button, and the way to add one on Android, where the texture_packs
// folder is in the app's private storage.
namespace bmh::texture_packs {
    // Asks for a .zip and installs it into packs_dir/NAME; `installed` runs once it's there.
    void ask_and_install(const std::filesystem::path& packs_dir, void (*installed)());
    // Asks, then removes every pack in packs_dir (Android).
    void ask_and_remove_all(const std::filesystem::path& packs_dir, void (*removed)());

    // The parts without any menus. The folder name a pack gets, from its file's name.
    std::string pack_name(const std::filesystem::path& zip_path);
    // Unpacks the pack's textures into `target` (made new; removed again if it fails). Returns
    // how many there were, or 0 with the reason in `error`.
    uint32_t extract(const std::filesystem::path& zip_path, const std::filesystem::path& target, std::string& error);
}

#endif
