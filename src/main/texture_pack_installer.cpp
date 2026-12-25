// Installs a Rice Video texture pack (an emulator's hires_texture pack) from a .zip: its textures
// go into texture_packs/NAME/. The zip is a file from the internet, so nothing in it is trusted:
// only .png files named as Rice textures are taken, each folder and file name is made a plain one
// (never a path out of the pack's folder), and sizes are checked while unpacking.
#include "bmh_texture_packs.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <functional>
#include <memory>
#include <system_error>
#include <thread>
#include <unordered_set>
#include <vector>

#include "miniz.h"
#include "miniz_zip.h"

#include "recompui/recompui.h"
#include "util/file.h"

namespace fs = std::filesystem;

namespace {
    // A texture of this size unpacked would be a 4096x4096 one stored without compression.
    constexpr mz_uint64 max_texture_bytes = 72ull * 1024 * 1024;
    constexpr mz_uint64 room_to_leave = 64ull * 1024 * 1024;

    struct FileCloser {
        void operator()(FILE* file) const {
            fclose(file);
        }
    };
    using File = std::unique_ptr<FILE, FileCloser>;

    File open_file(const fs::path& path, bool write) {
#ifdef _WIN32
        return File{ _wfopen(path.c_str(), write ? L"wb" : L"rb") };
#else
        return File{ fopen(path.c_str(), write ? "wb" : "rb") };
#endif
    }

    std::string lower(std::string text) {
        for (char& c : text) {
            c = char(std::tolower((unsigned char)c));
        }
        return text;
    }

    // Bytes that aren't UTF-8 (older zips name files in the PC's own encoding, such as Shift-JIS)
    // made '_': Windows can't make a path of them, and throws. The texture's hash is always ASCII.
    void only_utf8(std::string& name) {
        size_t i = 0;
        while (i < name.size()) {
            const unsigned char c = (unsigned char)name[i];
            const size_t more = c < 0x80 ? 0 : c >= 0xC2 && c <= 0xDF ? 1 : c >= 0xE0 && c <= 0xEF ? 2 : c >= 0xF0 && c <= 0xF4 ? 3 : SIZE_MAX;
            bool good = more != SIZE_MAX && i + more < name.size();
            for (size_t k = 1; good && k <= more; k++) {
                good = ((unsigned char)name[i + k] & 0xC0) == 0x80;
            }
            if (good && more >= 2) {
                // Overlong forms, surrogates and past U+10FFFF.
                const unsigned char d = (unsigned char)name[i + 1];
                good = !(c == 0xE0 && d < 0xA0) && !(c == 0xED && d > 0x9F) && !(c == 0xF0 && d < 0x90) && !(c == 0xF4 && d > 0x8F);
            }
            if (!good) {
                name[i++] = '_';
                continue;
            }
            i += more + 1;
        }
    }

    // One file or folder name that every system takes, or "" for one to leave out.
    std::string safe_name(std::string name) {
        only_utf8(name);
        for (char& c : name) {
            if ((unsigned char)c < 0x20 || c == 0x7F || std::string("<>:\"/\\|?*").find(c) != std::string::npos) {
                c = '_';
            }
        }
        // Windows drops dots and spaces at the end of a name; "." and ".." end up empty.
        while (!name.empty() && (name.back() == '.' || name.back() == ' ')) {
            name.pop_back();
        }
        if (name.size() > 120) {
            return {};
        }
        // Device names on Windows, with or without an extension.
        static const std::unordered_set<std::string> devices = {
            "con", "prn", "aux", "nul", "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9",
            "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9",
        };
        if (devices.contains(lower(name.substr(0, name.find('.'))))) {
            name = "_" + name;
        }
        return name;
    }

    // "GAME#CRC#FMT#SIZ_all.png" and the like (rt64_rice_hash.h).
    bool is_rice_texture(const std::string& name) {
        size_t hash = name.find('#');
        size_t underscore = name.rfind('_');
        return name.size() > 4 && lower(name.substr(name.size() - 4)) == ".png"
            && hash != std::string::npos && underscore != std::string::npos && underscore > hash;
    }

    fs::path utf8_path(const std::string& text) {
        return fs::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size()));
    }

    // The entry's path inside the pack's folder; empty if it isn't a Rice texture.
    fs::path entry_path(const std::string& name) {
        fs::path path;
        size_t start = 0;
        while (start <= name.size()) {
            size_t end = name.find_first_of("/\\", start);
            bool last = end == std::string::npos;
            std::string part = name.substr(start, last ? std::string::npos : end - start);
            if (part == "__MACOSX") {
                return {}; // macOS's extra data about each file
            }
            if (last && (part.starts_with("._") || !is_rice_texture(part))) {
                return {};
            }
            part = safe_name(part);
            if (last && part.empty()) {
                return {};
            }
            if (!part.empty()) {
                path /= utf8_path(part);
            }
            if (last) {
                break;
            }
            start = end + 1;
        }
        return path;
    }

    struct Output {
        FILE* file;
        mz_uint64 written = 0;
        mz_uint64 limit = 0;
    };

    size_t write_texture(void* opaque, mz_uint64, const void* data, size_t size) {
        Output& output = *static_cast<Output*>(opaque);
        // More than the zip said there would be: a damaged or a malicious one.
        if (size > output.limit - output.written) {
            return 0;
        }
        output.written += size;
        return fwrite(data, 1, size, output.file);
    }

    struct Zip {
        mz_zip_archive archive{};
        bool open = false;
        ~Zip() {
            if (open) {
                mz_zip_reader_end(&archive);
            }
        }
    };

    std::atomic<bool> busy = false;

    void finish(const std::string& text) {
        busy = false;
        recompui::close_prompt(); // "Installing"
        recompui::open_info_prompt("Texture Packs", text, "OK", [] {});
    }

    void install(const fs::path& zip_path, const fs::path& packs_dir, const std::string& name, void (*installed)()) {
        recompui::open_notification("Texture Packs", "Installing \"" + name + "\"...");
        std::thread([zip_path, packs_dir, name, installed] {
            std::string error;
            std::error_code ec;
            // Unpacked next to the packs' folder, so a pack is only ever there whole.
            fs::path unpacked = packs_dir;
            unpacked += "_new";
            uint32_t count = 0;
            try {
                count = bmh::texture_packs::extract(zip_path, unpacked, error);
            }
            catch (const std::exception& e) { // out of memory, or a name the system won't take
                printf("[BMH] texture pack: %s\n", e.what());
                error = "the .zip couldn't be read";
                fs::remove_all(unpacked, ec);
            }
            if (count != 0) {
                fs::path target = packs_dir / utf8_path(name);
                fs::create_directories(packs_dir, ec);
                fs::remove_all(target, ec); // the player chose Replace
                fs::rename(unpacked, target, ec);
                if (ec) {
                    std::error_code ignored;
                    fs::remove_all(unpacked, ignored);
                    error = "it couldn't be put in the texture_packs folder";
                    count = 0;
                }
            }
#if defined(__ANDROID__)
            fs::remove(zip_path, ec); // the file picker's copy, in the app's storage
#endif
            if (count == 0) {
                printf("[BMH] texture pack: couldn't install %s: %s\n", name.c_str(), error.c_str());
                finish("\"" + name + "\" couldn't be installed: " + error + ".");
                return;
            }
            printf("[BMH] texture pack: installed %s (%u textures)\n", name.c_str(), count);
            installed();
            finish("Installed \"" + name + "\" (" + std::to_string(count) + (count == 1 ? " texture)." : " textures)."));
        }).detach();
    }
}

std::string bmh::texture_packs::pack_name(const fs::path& zip_path) {
    std::u8string stem = zip_path.stem().u8string();
    std::string name = safe_name(std::string(reinterpret_cast<const char*>(stem.data()), stem.size()));
    while (!name.empty() && (name.front() == '.' || name.front() == ' ')) {
        name.erase(name.begin());
    }
    return name.empty() ? "pack" : name;
}

uint32_t bmh::texture_packs::extract(const fs::path& zip_path, const fs::path& target, std::string& error) {
    File file = open_file(zip_path, false);
    if (file == nullptr) {
        error = "the file couldn't be opened";
        return 0;
    }
    Zip zip;
    zip.open = mz_zip_reader_init_cfile(&zip.archive, file.get(), 0, 0);
    if (!zip.open) {
        error = "it isn't a .zip file (unpack a .rar or .7z and make a .zip of it)";
        return 0;
    }

    struct Texture {
        mz_uint index;
        mz_uint64 size;
        fs::path path;
    };
    std::vector<Texture> textures;
    std::unordered_set<std::string> seen;
    mz_uint64 total = 0;
    bool encrypted = false;
    bool rt64_pack = false;
    for (mz_uint i = 0; i < mz_zip_reader_get_num_files(&zip.archive); i++) {
        mz_zip_archive_file_stat stat;
        if (!mz_zip_reader_file_stat(&zip.archive, i, &stat) || stat.m_is_directory) {
            continue;
        }
        std::string name = stat.m_filename;
        rt64_pack = rt64_pack || name == "rt64.json" || lower(name).ends_with(".rtz");
        fs::path path = entry_path(name);
        if (path.empty()) {
            continue;
        }
        encrypted = encrypted || stat.m_is_encrypted;
        if (stat.m_uncomp_size > max_texture_bytes) {
            error = "a texture in it is too large";
            return 0;
        }
        std::u8string key = path.generic_u8string();
        if (!seen.insert(lower(std::string(reinterpret_cast<const char*>(key.data()), key.size()))).second) {
            continue; // there already (names that only differ in case are one file on Windows)
        }
        total += stat.m_uncomp_size;
        textures.push_back({ i, stat.m_uncomp_size, path });
    }
    if (encrypted) {
        error = "it needs a password";
        return 0;
    }
    if (textures.empty()) {
        error = rt64_pack
            ? "it's an RT64 pack: use Install Mods in the Mods menu for it"
            : "there are no Rice textures in it (.png files such as \"NAME#1234ABCD#0#2_all.png\")";
        return 0;
    }

    std::error_code ec;
    fs::remove_all(target, ec);
    if (!fs::create_directories(target, ec)) {
        error = "its folder couldn't be made";
        return 0;
    }
    auto fail = [&](const std::string& why) {
        std::error_code ignored;
        fs::remove_all(target, ignored);
        error = why;
        return 0u;
    };
    fs::space_info space = fs::space(target, ec);
    if (!ec && (space.available < room_to_leave || space.available - room_to_leave < total)) {
        return fail("there isn't enough free space (it needs " + std::to_string((total + room_to_leave) >> 20) + " MB)");
    }
    for (const Texture& texture : textures) {
        fs::path path = target / texture.path;
        fs::create_directories(path.parent_path(), ec);
        File out = open_file(path, true);
        if (out == nullptr) {
            return fail("a texture couldn't be written");
        }
        Output output{ out.get(), 0, texture.size };
        bool read = mz_zip_reader_extract_to_callback(&zip.archive, texture.index, write_texture, &output, 0);
        bool written = !ferror(out.get()) && fclose(out.release()) == 0;
        if (!written) {
            return fail("a texture couldn't be written");
        }
        if (!read || output.written != texture.size) {
            return fail("the .zip is damaged");
        }
    }
    return uint32_t(textures.size());
}

void bmh::texture_packs::ask_and_install(const fs::path& packs_dir, void (*installed)()) {
    recompui::file::open_file_dialog([packs_dir, installed](bool success, const fs::path& path) {
        if (!success || busy.exchange(true)) {
            return;
        }
        std::string name = pack_name(path);
        std::error_code ec;
        if (!fs::exists(packs_dir / utf8_path(name), ec)) {
            install(path, packs_dir, name, installed);
            return;
        }
        recompui::open_choice_prompt("Replace this texture pack?",
            "There is already a \"" + name + "\" in the texture_packs folder. Everything in it is deleted.",
            "Replace", "Cancel",
            [path, packs_dir, name, installed] { install(path, packs_dir, name, installed); },
            [] { busy = false; }, recompui::ButtonStyle::Danger, recompui::ButtonStyle::Tertiary);
    });
}

void bmh::texture_packs::ask_and_remove_all(const fs::path& packs_dir, void (*removed)()) {
    if (busy) {
        return;
    }
    std::error_code ec;
    std::string names;
    for (const fs::directory_entry& entry : fs::directory_iterator(packs_dir, ec)) {
        std::u8string name = entry.path().filename().u8string();
        names += (names.empty() ? "\"" : ", \"") + std::string(reinterpret_cast<const char*>(name.data()), name.size()) + "\"";
    }
    if (names.empty()) {
        recompui::open_info_prompt("Texture Packs", "No Rice packs are installed.", "OK", [] {});
        return;
    }
    recompui::open_choice_prompt("Remove the Rice packs?", names + " will be deleted.", "Remove", "Cancel",
        [packs_dir, removed] {
            std::error_code ec;
            for (const fs::directory_entry& entry : fs::directory_iterator(packs_dir, ec)) {
                std::error_code remove_ec;
                fs::remove_all(entry.path(), remove_ec);
            }
            removed();
        },
        [] {}, recompui::ButtonStyle::Danger, recompui::ButtonStyle::Tertiary);
}
