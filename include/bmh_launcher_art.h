#pragma once

namespace recompui {
    class LauncherMenu;
}

// The launcher's background, a slow starfield (src/main/launcher_art.cpp).
namespace bmh::launcher_art {
    void init(recompui::LauncherMenu* menu); // once, with the launcher's context open
    void update();                           // every frame the launcher is shown

    // The flags of the version picker, drawn at the first call: the image's name for "us", "jp" or "eu".
    const char* flag(const char* version);
}
