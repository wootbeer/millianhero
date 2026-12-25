# Android port: plan

Status: the native code builds and links (NDK r28c, arm64-v8a, with CMake alone) and the Java
code compiles against API 35; every native method has its Java side and the other way round. The
APK builds with Gradle from a fresh clone. Nothing has run on a device yet. Next: the owner runs
it on one (step 1 below).

## Decisions

- **The owner's Android setup from their earlier N64 ports**, reused as is where it fits:
  `android/`, `cmake/Android.cmake`, `cmake/CrossCompile.cmake`, `cmake/android/`,
  `src/android/` and the Android lib-patches. The submodules are at the same commits as
  there, so the patches apply unchanged.
- **Branch `android`** of this repo, kept equal to `main` (CLAUDE.md); `main`'s desktop
  build stays unaffected (all Android code is behind `ANDROID` / `__ANDROID__` or
  `CMAKE_CROSSCOMPILING`).
- **Ship the compiled game code in the APK**, like the Windows and Linux releases, for every
  version generated on desktop (USA, Europe, Japan). The user supplies their own ROM; the APK
  contains no ROM data (the build checks).
- **Android Studio workflow**: a second local checkout on that branch; open its `android/`
  folder, press Run (android/README.md).

## Toolchain

Android Gradle Plugin 9.3.2, Gradle wrapper 9.5.0, NDK r28c (28.2.13676358), SDK CMake
3.31.6 (not 4.x), `compileSdk`/`targetSdk` 35, `minSdk` 28 (lib/SlotMap's `aligned_alloc`),
`arm64-v8a` only, `ANDROID_STL=c++_shared`, debug builds `RelWithDebInfo`. SDL 2.32.10 and
FreeType 2.13.3 built from source (SHA-256 pinned). App id `io.github.wootbeer.millianhero`.
`cmake/Android.cmake` turns FMA contraction off, so floating-point results match the PC's.

## Known device limits (from the earlier ports)

- Vulkan with descriptor indexing is required (`shaderSampledImageArrayNonUniformIndexing`):
  RT64's shaders declare texture arrays of 8192. Older Mali GPUs (e.g. the G52) lack it and
  show a black screen; plume logs the features at start ("Vulkan descriptor indexing: ...").
- Adreno: the plume and rt64 Android patches (descriptor pool size, read-only depth, dithered
  alpha compare drawn with the ubershader) are in. Qualcomm drivers older than 0x80212000 crashed
  copying a rendered frame back to the console's memory (Adreno 618 and 630, other ports): that
  copy (Render to RAM) is off on them (lib-patches/rt64/0031).
- Samsung and Mali: compared with the owner's other ports, every fix they have is in: no crash on
  pipelines the driver refuses, shaders without non-uniform indexing, framebuffer shaders without
  storage formats, present wait only where the loader has it, the surface after the background.
- Slow phones: Android starts at 2x resolution, the original frame rate and no MSAA
  (lib-patches/RecompFrontend/0031), bloom is softer (rt64 0033), and `src/android/perf.cpp`
  keeps the game's threads on the fast cores and tells Android how long frames take. The log has
  the frame rate, the busiest threads and slow frames (tag BMH), and RT64's own times (rt64 0032).
- Xbox pads: the community controller list goes to SDL without its Android Xbox entries, some of
  which put a trigger on the right stick (`src/main/main.cpp`).

## Order of work

1. Owner: build from the Android checkout, run it on a device, send `adb logcat -s BMH`
   (and the native crash report if it crashes).
2. Fix what comes up, then check against the PC: Original vs Display refresh rate (camera
   and Bomberman smoothness), 4:3 vs Expand, Resolution, MSAA, Screen Filter, Bloom, the
   first time effects appear (shader descriptions kept from run 2 on), background and back.
3. Touch controls on a phone (below).
4. Check the pause in the background (not in netplay) and netplay: the join code's keyboard,
   the CHAT button (`ChatButtonView`, right of START) and the chat above the keyboard.
5. Release: signing (keystore.properties), versionCode/versionName following the PC release.

## Touch controls

`src/android/touch_controls.cpp`, on descore's touch module (`src/android/descore/touch/`):
an analog stick bottom left (Bomberman moves with the stick) and A, B, Z, R,
START and MENU. While the game takes input every touch goes to the on-screen controls and
none to SDL; under the menus and on the launcher touches go to SDL. Settings on the Touch tab
(`src/main/game_config.cpp`, Android only): On-screen Buttons Auto (shown unless a gamepad is
connected) / Always / Never, Button Size, Button Opacity.

To check on a device: the layout on a phone, the stick's feel (dead zone, reach), two fingers
at once, the menu opening mid-touch.

## Features on Android

| feature | state |
| --- | --- |
| Add to Steam (launcher) | hidden on Android |
| Texture Packs, Open Folder | button hidden (app storage can't be opened by a file manager) |
| Rice texture packs | Install Pack (Graphics tab) unpacks a .zip, tested on Linux; the picker and Remove Packs untested on Android |
| Custom GPU drivers (Graphics tab, GPU Driver) | from the owner's other ports, where it runs; untested here |
| Loading screen | from the owner's other ports; untested here |
| RT64 packs (.rtz, Mods tab, Install Mods) | registered with the mod loader (src/main/main.cpp), tested on Linux; the picker allows several files; untested on Android |
| Screen Filter, Bloom, MSAA | to test |

## Progress

- A debug APK (0.0.1, every version) builds from a fresh clone by README.md's
  steps, on Linux: debug-signed, 16 KB aligned, no ROM in it. Not run on a
  device yet: that's step 1.
