#ifndef __BMH_ANDROID_H__
#define __BMH_ANDROID_H__

#include <cstdint>

#if defined(__ANDROID__)
namespace recomp::config { class Config; }

namespace bmh::android {
    // Called first thing in main(): sends stdout/stderr to logcat (tag "BMH") and log.txt, lets
    // the renderer find the game's surface again after the app was in the background, and makes
    // the app's private storage folder the working directory, which is where the activity has
    // copied assets/ and where relative paths such as crash_log.txt land.
    void startup();

    // The on-screen touch controls (src/android/touch_controls.cpp): ORs in the N64 buttons they
    // hold, and puts in the on-screen stick (-1 to 1) while it's pushed further than x, y.
    void add_touch_input(uint16_t* buttons, float* x, float* y);

    // Their settings, from the Touch tab (src/main/game_config.cpp). Auto: shown unless
    // a gamepad is connected.
    enum class TouchButtons : uint32_t {
        Auto = 0,
        Always = 1,
        Never = 2,
    };
    void set_touch_buttons(TouchButtons buttons);
    void set_touch_size(double percent);   // 90-180
    void set_touch_opacity(double percent); // 30-100
    void set_chat_button(bool shown);
    // The Touch tab's Chat Button: whether netplay's CHAT button shows (ChatButtonView).
    bool chat_button();

    // While the app is in the background: returns once it's back in front.
    void wait_while_in_background();

    // Once a game frame: tells Android which threads the frames need and how long they take, and
    // logs the frame rate every 10 seconds (src/android/perf.cpp).
    void perf_frame();

    // The Graphics tab's GPU Driver option and its Install Driver button: the phone's own Vulkan
    // driver or a custom one such as Turnip (src/android/android_gpu.cpp).
    void add_gpu_driver_option(recomp::config::Config& graphics);
    // Once the config is loaded and before the renderer starts: opens the chosen driver for plume.
    // A driver that didn't get the game started last time is dropped for the phone's own.
    void load_gpu_driver();
    // On a quit or the app going to the background: a custom driver in use counts as having started.
    void gpu_driver_ran();
}
#endif

#endif
