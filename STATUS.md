# Status log

How each piece of the port was found and fixed, newest last. PROGRESS.md is
the short version.

## Round 1: ROM analysis, symbol files, first recompile, project setup

### The versions

The USA (`NBDE`) and Japanese (`NBDJ`) ROMs are 12 MiB each. Their code is
laid out the same way but differs (text, fixes) and sits at different
addresses from the first segment on: the Japanese boot segment's BSS starts
`0x160` bytes earlier, so everything after it moves. They can't share one
recompiled build the way a translation patch could, so each version is
recompiled from its own ROM:

- every function gets its version's prefix (`us_func_80001234`,
  `us_ovl_<ROM>_<VRAM>` for overlays), so both versions link into one
  program;
- libultra functions the runtime replaces (N64Recomp's reimplemented and
  ignored lists) keep their exact names, since the recompiled code calls
  them by name;
- the generated `recomp_entrypoint` is renamed per version
  (`recomp_entrypoint=bmh_us_entrypoint` when compiling that version's code);
- each version's `recomp_overlays.inl` is included in its own namespace
  (`src/main/register_overlays.cpp`), and only the running version's section
  table is registered, through a `register_code` callback on the runtime's
  GameEntry (`lib-patches/N64ModernRuntime/0003-register-code-per-game.patch`),
  called before the game starts;
- each version's `lookup.cpp` is left out of the build: the runtime doesn't
  use it, and every version's defines the same names.

### Segments

`tools/segments.py` finds every version's code segments from the game's own
code, so nothing is hand-copied per version:

- the boot segment from the entry code at ROM `0x1000` (its BSS start from the
  `lui`/`addiu $t0` pair there);
- the loader (`rom, ram, size`) as the most common target of calls with
  constant arguments; the game segment and the B overlays are loaded through
  it with constants, found by constant propagation into each `jal`;
- the A overlays from the `{start, end}` table the loader is given entries of.

Each segment's text size comes from walking its functions: a function ends
at `jr $ra` (or `eret`) with no forward branch pending; the walk carries on
while the next word starts a function (a `jal` target, a stack frame, an empty
`jr $ra; nop`, or the target of a pointer in the segment) or while there are
`jal` targets further on. Segments with no code at all (graphics and tables
loaded by the same loader) come out as data.

The boot segment's code ends before rspboot and the microcodes, and the game
segment's before its data; checked by disassembling past each end.

50 code segments in the USA version, 49 in the Japanese one (the USA one has
an extra B overlay).

### Symbols

`tools/gen_syms_toml.py` builds each version's N64Recomp symbol file from:

- spimdisasm's function lists per segment (`tools/run_spimdisasm.py`,
  `--compiler IDO`);
- n64sym's libultra names, scanned in the RAM image of the boot and game
  segments (`tools/ram_image.py`). n64sym also matches the iQue (`osBb`),
  64DD (`leo`), MusyX and `n_al` signatures, which this game doesn't use, and
  small functions that match several places: those are dropped.

Two things needed handling for N64Recomp to accept the code:

- `osWritebackDCache` and friends use the `cache` instruction, which N64Recomp
  can't translate; once n64sym names them, the runtime's versions are used.
- `__osException` falls through into the rest of the exception handler
  (`send_mesg` and others, reading cop0 registers N64Recomp doesn't handle).
  The whole handler is one ignored function.

Result: 5,465 functions in the USA version, 5,457 in the Japanese one, both
recompiling with no errors.

### Loading code

The loader copies in `0x4000`-byte DMAs, so the runtime, which registers a
code section only when one DMA covers it, never sees a segment load. A hook
after the copy loop (`bmh.<version>.toml`) calls
`src/game/overlay_loader.cpp`, which unloads whatever was in the overlay areas
and registers the loaded code. On the first call it also drops the sections
the runtime registered at startup as if they were loaded right after the boot
segment.

### Audio

The game uses libultra's standard `al` library and its `aspMain` microcode
(not `n_al`). The microcode text is the same in both versions, `0xE20` bytes
(it ends with a jump back to the command dispatch). RSPRecomp needs the
command handlers as extra branch targets: they're the dispatch table in the
first halfwords of the microcode's data.

### Frame swap

The game hands finished frames to `osViSwapBuffer` from one place
(`us_func_80002574` / `jp_func_800023E4`). A hook there runs the menus' and
mods' per-frame UI callbacks.

### Project

Started from this author's Sin and Punishment port (snprecomp): the launcher,
settings, renderer and runtime fixes (`lib-patches/`), Android build. The
Sin and Punishment specific parts (widescreen, aiming, second player,
Spanish voices, extras, its patches library) were removed.

## Round 2: first boot

Both versions now boot and play the intro (tested on Linux with a software
Vulkan driver; screenshots of the USA and Japanese intros). What it took:

### Libultra functions n64sym missed

When n64sym doesn't name a libultra function, its recompiled copy is used
instead of the runtime's. That links but does the wrong thing: the copy
works on the game's own OS data, which nothing updates. Found one at a time,
each the twin of a function n64sym did name, and added to `EXTRA_NAMES` in
`tools/gen_syms_toml.py`:

- `osEepromLongRead` (next to `osEepromLongWrite`): the copy hung reading the
  save.
- `osViGetNextFramebuffer` (next to `osViGetCurrentFramebuffer`): the game's
  scheduler holds a graphics task while the next and current framebuffers
  differ (a swap still pending). The copy read the game's `__osViNext`,
  never updated, so the scheduler held every task after the first frame: one
  frame, then black, with the game running on underneath (scenes ending on
  their timers, audio playing).

The others the link needed (`osMotorStart`, `__osSiGetAccess` and so on) are
listed there too. The remaining names the runtime replaces and the symbol files
lack (`osViSetXScale`, `osAiGetStatus`, `osPiGetStatus`, the Flash and Voice
functions, ...) were checked: this game doesn't link them.

### Hardware reads in game code

- The game reads `SI_STATUS` (`0xA4800018`) itself, outside libultra
  (`us_func_8001EEB0` / `jp_func_8001ECB0`), which crashes in the recompiled
  code. An instruction patch in each `bmh.<version>.toml` reads it as 0 (not
  busy).
- The audio code's frame size check compares a signed sample count with an
  unsigned compare, so a negative count passed as a huge one and overran the
  runtime's audio queue. Patched to a signed compare (`us_func_8000DA70` /
  `jp_func_8000D870`).

`tools/find_spin_loops.py` lists the loops that poll memory with no OS call;
the game has none (the ones it lists are bounded library loops and a tree
search), so no busy-wait hooks are needed.

### Debug log

`BMH_DEBUG_LOG=1` in the environment prints each segment load and a frame count
(`include/bmh_debug_log.h`), which showed the stall above: loads carrying on
with no frames.

## Round 3: audio crackling

Reported on Windows: crackling, like clipping. The game's own mix is clean
(dumped to a file: no sample at full scale, no jumps where one audio frame
meets the next). The cause is the queue length the game aims for. It sizes
each audio frame as "one frame's samples, minus what `osAiGetLength` says is
left, plus 80", the SDK's way: on the N64 that's what's left of the buffer
playing, so it settles at about 100 samples. The runtime reports the whole
host queue (less half a VI), so the game kept about 7 ms queued, less than
the 512 frames SDL takes from it at a time; each time the queue held less, SDL
played silence for the rest. `audio_headroom_vis` (`src/main/main.cpp`) now
holds 2 VIs back from what the game is told, so it keeps about 40 ms queued.

`BMH_DEBUG_LOG=1` prints a line every 600 audio frames: how often the queue
was empty when a frame arrived, and the average and lowest amount queued. (On
Linux with SDL's dummy audio driver the queue fills to the 200 ms cap instead:
that driver doesn't play in real time, so it can't show this problem.)

## The Japanese version with English text

The General tab's English Text (Japanese Version), off by default; read as the
game starts. Works in every scene checked so far. While the Japanese version
runs, src/game/english_text.cpp
reads the USA ROM installed beside it (both ROMs are needed) and replaces what
holds the text. There are seven kinds:

- **Pictures** (title, menus' labels, save slots, planet names). The menus'
  sprite data (Japan ROM 0x149EC0, USA 0x147BB0, both loaded to 0x80320000)
  says what each sprite is made of, where its picture's file is in the ROM
  and where the parts are in it. The two versions' line up, except for two
  pieces only the USA version has (0x1484-0x1508 and 0x60 bytes in all), so
  the USA values go into the Japanese layout with their pointers moved. The
  files' addresses stay Japanese, and each file is replaced as it's loaded:
  the pairs come from the same data. 68 files, 25 of them different. Some of
  the USA files are larger, so the game is told the USA file's end before it
  takes memory for one (bmh_english_file_end).
- **The pause menu's pictures** (Japan 0x6511F0, USA 0x64EC60), loaded before
  each stage; the same size and layout once decoded.
- **The font** (Japan 0x64D4A0, USA 0x64C3C0), loaded before each scene.
- **String tables** in the main segment: tables of pointers to strings of
  16-bit glyph numbers. The Japanese pointers go to copies of the USA
  strings in the runtime's heap (0x81000000 and up, which the game reads).

  | Japan table | USA table | entries |
  |---|---|---|
  | 0x80102630 | 0x8010289C | 7 |
  | 0x80103A9C | 0x80103CDC | 6 |
  | 0x80104524 | 0x80104A14 | 84 |
  | 0x80106618 | 0x80106CFC | 41 |
  | 0x8010FA10 | 0x80110D4C | 233 (the story's lines) |

  The last three have a header a number shorter in the USA version (0xA
  bytes, not 0xC). For the story's lines, the number left out is how long
  the line shows: the USA version has those times in a table of their own
  (0x80110B78).
- **The menus' messages** (the box at the bottom): packed glyph numbers in
  each menu's overlay, -1 ending each, drawn by number by jp_func_80063D38
  (USA us_func_80063C58) at an x given by the code. Its table and x become
  the USA version's. jp_func_80063CC8 draws the arrow beside a yes/no.
- **The sound test's names**, in the options' overlay (Japan 0x80333A7C, USA
  0x8033416C): songs, then 127 sound effects. The Japanese version lists 11
  of the USA version's 32 songs, matched by song number (0x80333D24,
  0x80334468), and keeps its own numbering.
- **Letter sizes.** The USA font's letters are 8 wide, 32 to a row; the
  Japanese font's are 16 wide, 16 to a row. The versions' text code differs
  only in the numbers that follow from that. Every function of the main
  segment was paired with its USA twin (2014 of 2026) and the constants
  compared, and the same for eight menu overlays; the hooks at the end of
  bmh.jp.toml correct each number that differs because of the text. They do
  nothing unless English text is on.

Compared with the USA version side by side: the title, the file select with
its message box and save slots, the options page, the score screen, the area
select, the start of a stage, and the first part of a new game's opening (the
lines, and when they come and go). Plain Japanese is unchanged.

Also the copy and clear questions, a planet's score list, the sound test and
the pause menu.

Is anything left in Japanese? The two ROMs' file tables line up entry for
entry (about 700 files): the only ones that differ are the menus', all
replaced. Outside the tables, what differs is the font and the pause menu
(replaced), a small part at 0x652490-0x655010 inside the pause menu's file,
and 0x6B4480 on, in the range the tables don't list (not text by its look;
probably sound samples, not confirmed). Every string drawer takes its strings
from the tables above.

Later scenes sampled with BMH_DEBUG_LEVEL, English mode only: story maps 139,
154, 156, 162 and 164 and the start of the credits (187) read cleanly, and
stages 5, 13, 24 and 65 run. The number drawn into a line
(jp_func_80089DE0) is only in story maps 173 and 174 (the Slider Race's time)
and 180 and 185 (the total score): the English line's pixels are the USA
version's in 173, 180 and 185. The other 36 story maps with text (128 to
186) read cleanly too, and pausing in netplay with English text shows the same
menu on both sides and stays in sync.

Known differences left alone: jp_func_800714B0 counts to 0x1F where the USA version counts to 0x2E, jp_func_800842DC and
jp_func_80084350 use 0x12C where it uses 0xB4, and one screen only the USA
version has. None is known to be about text.

Netplay: the story's line times and the string pointers are part of the
game's state, so the host's choice is used by both (SharedSettings), and a
joiner without the USA ROM is told so and can't join. Checked with the option
on for the host only: both show English, 0 of 1,867 frames differ through a
new game's opening. Alone without the USA ROM, the option does nothing.


## Crash as a stage started, with a slow renderer

Found by starting every stage, scene and arena (maps 1 to 126) in both versions on a slow
machine: 5 of the first 128 runs crashed (maps 10, 13, 38, 59) in RT64's display list loop, reading past the
console's 8 MB. With the renderer held 45 ms a frame, map 13 crashed at the same command every
time: a model's list at 0x286F18, which the next stage's files had been loaded over while the
renderer was on it.

The game draws in two buffers and loads files with nothing but time between the two: on the
console a frame has long been read. Two places relied on that:

- **The end of a scene** (`us_func_80000964`, `jp_func_800008C0`: the loop every scene runs
  in): 16 retraces after the last frame it returns, whatever is still being drawn. The late
  frames' "done" messages were then taken for the next scene's, which built up to 4 to 6 frames
  in its two buffers; sending a buffer's task again while the scheduler had it broke its list
  and lost frames. The loop now goes on until its own frames are done (`bmh_scene_countdown`).
- **Loads during a scene** (the loader, `us_func_8000068C`, `jp_func_80000670`): before copying,
  the frames the scheduler still holds are handed over and the renderer reads them to the end
  (`bmh_before_load`, lib-patches/N64ModernRuntime/0009). Both are in
  `src/game/overlay_loader.cpp`.

The lost frames could also stop the game for good, on a blank screen or halfway through a fade:
other runs of the first 128 did (maps 15, 21, 24, 33, 40, 44, 47 among them).

Checked with the renderer held 45 to 120 ms a frame, four games at once: never more than 2
frames out, each scene ends with none, no crash. Netplay on map 13 with one player's renderer
held 40 ms: 0 of 1,399 frames differ (Japan, the joiner's), 0 of 1,443 (USA, the host's). Then
the other 124 runs and those that crashed, with the renderer held 30 ms a frame: none crashes
or stops. Those that had stopped, run again: all play. Last, on the finished build, the 96 stage
runs only the old build had done and the story scenes (maps 128 to 187, both versions): 216 of
216 play.

## Stage select that ignored every button

A test that jumped to map 107 (planet 4) with a save still on planet 1 came out at a stage select
that ignored every button. With the earlier planets cleared in memory it answers, so the game's
own route is fine. Level Select turned on for a stage and off before its end leaves a player in
the same place. `bmh_cheat_map_start` now opens the map for that visit when the current planet's
first stage is closed; the progress bytes go back when the map ends. Checked in both versions.

## Fixes from the owner's other ports

- Netplay between a PC and a phone: the stick's conversion (N64ModernRuntime 0010) and player 2's
  stick turned by the camera (`portable_sincos`, src/game/coop.cpp) no longer use the C library's
  sin, cos and atan2, whose last bit can differ between the two. The conversion gives the same
  stick as before at all but 29 of 4 million positions, and those by one step. PC to PC, both
  players moving on map 66: 0 of 1,423 frames differ. PC to phone hasn't been tried.
- Thread queues (N64ModernRuntime 0011), Windows display scaling, the community controller list
  (src/main/main.cpp). Display scaling needs a check on Windows.
- Android: android/PLAN.md. Render to RAM off, as older Adreno drivers get, was compared on
  desktop with it on: title, file menu, two stages, stage select and pause draw the same.

## Long sessions

- The intro and demos looping for 25 minutes, both versions: no crash; memory settles at about
  468 MB within two minutes and grows 1 MB in the 23 after that; threads and open files don't grow.
- Netplay for nine minutes on one PC (USA), random sticks and buttons from both players, through
  scenes, the stage select, the title and map 66: 0 of 6,331 frames differ. Little of it was in
  stages.
- The netplay server's checks: `node tools/matchmaker/test.mjs`. It found that IPv6 players shared
  one limit on new public games; fixed in worker.js, which still has to be deployed.

## RT64 texture packs (.rtz)

- They installed but were skipped as "non-mod": each project has to register the format, and this
  one didn't. `register_texture_pack_type` (src/main/main.cpp) does, before `recomp::start`.
- A pack without a mod.json is named after its file. N64ModernRuntime 0012 uses UTF-8 for that name,
  its settings file and the extension looked up in the folder scan, as `string()` throws on Windows
  for characters outside the system's code page.
- Netplay turns mods off for the session without saving that, but starting the game saves mods.json
  anyway, with everything off. N64ModernRuntime 0013 keeps saving what the player had on.
- Checked on Linux with small made-up packs on the file screen: listed; turned off and on and dragged
  into another order while running, the higher one winning; a Japanese file name; an RT64 pack over a
  Rice one; textures in an .nrm; a code mod in an .nrm. In netplay RT64 packs are off (Rice packs stay
  on), 0 of 1,331 frames differ, and mods.json keeps each player's choice.
- Not tested: Windows (the file name fix especially), Android, the Install Mods button, a real pack.
  A Japanese pack name shows as empty boxes: the menu's font has no Japanese.

## Rice textures in two files; mod installer names

- `_rgb.png` and `_a.png` have the same key, so either was used, and a mask could be drawn as the
  picture. rt64 0020 now uses a whole picture first, then the two together (within one folder); `_a`
  alone is ignored. Compared on the file screen, old build and new, with made-up textures.
- Empty, cut-off and junk pictures in a Rice or RT64 pack are skipped and the game's own drawn.
- RecompFrontend 0032: the installer's messages use UTF-8 file names, as `string()` can throw on
  Windows (not run on Windows).
- RecompFrontend 0033: the installer joined a zip entry's whole name to the mods folder, so
  `../../x.so` was written outside it (reproduced with a `.rtz`). Only the name after the last `/`, `\` or `:`
  is used; two entries with one name are refused.
- rt64 0034: `NFD_Quit()` aborts if `NFD_Init()` failed (Linux without a session bus).
- Install Mods run on Linux with a stand-in for the desktop's file window: `.rtz`, `.nrm`, a Japanese
  name, zips with folders, junk files, and names pointing outside. Not on Windows or Android.

## The European version

- The ROM (`syms/rom_info.md`) has the USA version's 50 segments and the same number of functions.
  `tools/match_versions.py` lines the two up: the only code added is four instructions around
  0x80023DC0 (health, 0x80165244, isn't lowered when it's already 0). Everything else that differs is
  a ROM address of data, or one data word: 0x8004A280 in the USA version is 0, 0x8004A290 here is 1.
  That is the game's PAL switch: PAL video mode, audio frames sized for 50 a second.
- Nothing in the game's logic makes up for 50 Hz, so it plays 5/6 as fast, as on a PAL console. No
  60 Hz option: the USA ROM is that game.
- The runtime's 60 retraces a second became `ultramodern::set_vi_rate` (N64ModernRuntime 0014), set to
  50 as the European code is registered; RT64 counts frames from 50 for a PAL picture (rt64 0035).
  Measured by the audio frames: 49.3 to 50.0 a second, against 58.8 to 59.8 for the USA version in
  the same test.
- The game squeezes its picture for PAL TVs (osViSetYScale 0.8333 and a later start). `bmh.eu.toml`,
  "The PAL picture", takes that out, so the picture is the USA one.
- Variables below 0x80140000 are 16 bytes on from the USA version's, the rest are the same
  (`eu_address`, include/bmh_versions.h); GameShark codes are moved the same way.
- Checked: launcher with three versions, file screen, score and sound test, hacks (bombs, fire, gems),
  every map and scene from 0 to 187 for about 20 seconds each (188 and up aren't in the level table and
  crash in the USA version too), and netplay on maps 5 and 60 (0 of 783 and 0 of 832 frames differ).
- Also: with the host on the USA ROM and the joiner on the European one, the joiner is told which ROM each has; co-op in 18
  European stages, map 94 (a vehicle) among them. The retrace clock counts afresh when its rate
  changes (0014), so starting from the launcher can't make it wait.

## Install Pack; Android loading screen and GPU drivers

- `src/main/texture_pack_installer.cpp` unpacks a Rice pack's .zip beside `texture_packs` and moves it in
  whole. Only .png files named as Rice textures are taken; every folder and file name is made a
  plain one, sizes are checked against what the zip says and the free space. Run with GCC's
  sanitizers on good, damaged, encrypted and lying zips, names that point outside, names Windows
  can't have, and a .rar; then from the menu on Linux with a stand-in for the desktop's file window
  (install, replace, a zip with no textures). Not on Windows or Android.
- The loading screen (rt64 0036, src/android/loading_screen.cpp, LoadingView.java) and custom GPU drivers
  (plume 0015, src/android/android_gpu.cpp, GpuDriverInstaller.java, libadrenotools) come from the
  owner's other ports. They compile into the APK, with libadrenotools' two hook libraries; not run
  on a device here. The hooks have to be in Gradle's `targets`, or the APK is made without them.

## Gray and white side bars

- In widescreen the title, stage select, score and stage-end screens had white or gray sides: they
  clear the screen to that color, and their picture is only 320 wide. Five overlays (six in the USA
  and European versions) now clear to black: "Side bars" in `bmh.*.toml`. Compared before and after;
  the pictures themselves are the same.

## Bomb timing

- Read from the running game's memory (objects 2 to 5, map 5), Linux software rendering. From the
  button to the bomb being gone:

  | Version | Frame rate setting | Thrown | Set on the ground |
  |---|---|---|---|
  | USA | Original | 0.80 s | 3.53 s |
  | USA | Display (60) | 0.80 s | 3.54 s |
  | USA | Manual, 240 | 0.80 s | 3.53 s |
  | Japan | Original | 0.83 s | 3.53 s |
  | Japan | Manual, 240 | 0.80 s | 3.54 s |
  | Europe | Original | 0.96 s | 4.24 s |
  | Europe | Manual, 240 | 0.96 s | 4.24 s |

  USA at Manual, 120: 0.80 s thrown; not measured on the ground. Japan's 0.83 has two more retraces
  in the wind-up, before the bomb leaves the hand.
- A set bomb is 212 retraces: 12 to put it down and 200 of fuse, with an update of the game every
  second one. Europe's are the same at 50 a second.
- The machine couldn't draw 240 a second: 60 to 90 pictures a second were shown in the stage, from
  about 40 game pictures, so the in-between frames were on and the times held with drawing behind.
  Not measured: a real 120 Hz or faster display, and Lossless Scaling.

## Saved stats past the game's limits

- The game's check of a save file (func_80025A1C, Japan func_8002592C) takes bomb and fire power
  below 4, health and max health below 9 and gems below 200; any other makes the file read as damaged:
  NO FILE. The Max hacks set 8, and the Japanese version saves it (so does Keep Stats elsewhere).
- bmh_cheat_limit_saved_stats keeps to the limits as a file is saved, and bmh_cheat_repair_file puts
  a file right before the check, only when its byte sum is right.
- Checked: seen on Japan and USA with the old build (stage cleared with both hacks on Max, then the
  file screen after a restart); with the fix the file shows in all three versions, and the files the
  old build saved are back in Japan and USA.
- The touch controls' C buttons aren't tried on a device yet.

## Pictures in between

- The game updates every second retrace: 30 a second, 25 in Europe (divider 0x8016527C, counter
  0x80165284). Its scene loop drew at every retrace, so each picture went out twice and RT64 counted
  60 a second, nothing to fill in on a 60 Hz display. An earlier note here that it updates 60 times
  a second was wrong. The second drawing still runs, as skies and such move on with it, but
  isn't sent ("One picture per update", bmh.*.toml; src/game/overlay_loader.cpp). The Original
  frame rate setting now shows the game's own 30. A recording from Windows with
  a forward and backward step in turn matched the game code from before this change at 144 Hz here
  (23 of 59 steps backward; none with the current code): that build had old RecompiledFuncs. The
  build now checks them (cmake/CheckRecompiledFuncs.cmake).
- What blinks counts drawings and hides at every other one (the player after a hit, the health bar on hot
  floors), so with two per picture it was hidden in all of them. The unsent drawing's count is now taken back
  (bmh::coop::count_blinks). BMH_DEBUG_HURT=<updates> has both players blink. The scene draw has no other
  such counter.
- The camera is multiplied into every object's matrix. RT64 now gets it from guLookAt, and an ID for
  each object's part and model (src/game/interpolation.cpp). A camera that moves over 400 units or turns
  over 30 degrees in one update isn't interpolated.
- Fades: rt64 0037 interpolates the alpha of a rectangle over the whole picture. The sky:
  rt64 0038 slides rectangles by the movement given with them (src/game/sky.cpp). The sky with waves
  still moves at the game's rate.
- Measured from recordings at 60 a second, Linux software rendering: intro scenes went from about 30
  different pictures a second to 60, most of them; the sky in a turn from 4 and 0 pixels in turn to
  2 each; the title and menu fades from a step every second picture to every one.
- Checked after: bomb times (0.80 and 3.53 s USA and Japan, 0.96 and 4.24 s Europe), netplay on the USA
  version (0 of 1195 frames differ), a stage in all three versions, co-op, a vehicle stage. Not on a
  real GPU, a display above 60 Hz or a phone.
