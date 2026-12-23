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

In progress, behind a test switch (BMH_ENGLISH_TEXT): src/game/english_text.cpp
reads the USA ROM installed beside the Japanese one and, as the Japanese
version loads each file in its table, puts the USA version's file in its
place. Checked so far: the file select's labels show in English and the game
plays on into a stage; the swapped scene file loads before each scene with
no crash.

Found next: the file select's message box shows broken characters with the
swap on. Its string is still the Japanese version's (held with the code: the
game segment, or the file select's overlay at 0x80330000, which can't be
swapped whole), drawn with the USA font the title's file now brings. Strings
held with the code need their own replacement: where the Japanese version
draws a string, the USA version's matching string instead, from the two
versions' string tables matched up (the way the cheats' addresses were
matched, through twin functions). 

The intro's strings are the first held with the code to be replaced: the
two versions' tables (USA 0x8010289C, Japan 0x80102630, matched through twin
functions, 7 strings each) and the string the intro shows (USA 0x801347E8,
Japan 0x801334B8). At the start of the Japanese text drawing
(jp_func_8005C15C, twin of us_func_8005C2BC) the string about to be drawn,
when it's one of the Japanese table's, becomes the USA one, copied from the
USA ROM into the runtime's heap (past the game's 8 MB). It runs with no crash,
but where these 7 strings show is still to find: the function runs on the
way through the file select with no string to draw (the pointer stays 0),
and the intro and the file select's message box use other text. The
decomp's "Demo" names may not mean the intro.

Which file brings the font: with the title's file left unswapped, the file
select's labels still show in English and its message box and the save
slots' planet and area lines are still broken. The labels and the font come
with the file loaded to 0x80383000 before the menus (USA 0xB69820); the
broken lines are text the Japanese code puts together itself (its own glyph
numbers) and draws with that font. Neither named glyph function
(Cutscene_RenderChar, Japan jp_func_8008A7B4; Demo_RenderChar, Japan
jp_func_8005BE10) is called on the way through the file select: its text
has a drawer of its own, still to find.

The file select's code: all 21 functions of the Japanese overlay (ROM
0x155E20, at 0x80330000) have an exact USA twin, 17 of them in the USA's
overlay at ROM 0x153B70. Their data addresses differ by the overlay's own
layout (most Japanese data sits 0x40 below the USA's) and by a few
globals (the current file, 0x8013355C in Japan, 0x8013488C in the USA);
none of the data they point to looks like text, and no code points into
the file loaded to 0x80383000. So the message box's strings are reached
through a pointer the code is given (a table in a loaded file, or built
at run time). With the file select up, RAM holds five tables of pointers to strings
(16-bit glyph numbers, 0xFFFF ending a line), in the main segment's data,
each with a USA twin of the same number of entries:

| Japan table | USA table | entries | Japan strings | USA strings |
|---|---|---|---|---|
| 0x80102630 | 0x8010289C | 7 | 0x138 bytes | 0x144 bytes |
| 0x80103A9C | 0x80103CDC | 6 | 0x110 | 0x110 |
| 0x80104524 | 0x80104A14 | 84 | 0xA44 | 0xCF4 |
| 0x80106618 | 0x80106CFC | 41 | 0xE78 | 0x106C |
| 0x8010FA10 | 0x80110D4C | 233 | 0x3110 | 0x3D6C |

(Each table's strings run from its first string up to the table; some
strings hold more after their first line end, so they're copied as a
block.) Pointing all 371 Japanese entries at copies of the USA strings (in
the runtime's heap, 0x81000000 and up, which the game reads fine: the
Japanese strings moved there still show) changes nothing on the file
select: its message box stays broken. The box only shows while a file is
highlighted, about a second on the test route; holding there (only the
first press on the file select) shows it, and its text changes as it
goes, so it looks built at run time rather than taken from these tables.
Where these tables' strings are drawn is still to find; the code is not
kept until that's known.

The box's message isn't handed to any function as glyph numbers: with the
box held on screen, every call the file select's code makes outside its
overlay (56 functions) was logged for an argument pointing at a 0xFFFF-ended
glyph string, or at a structure holding a pointer to one, and none did.
The overlay's code and data hold no address or segment offset into the file
loaded to 0x80383000 at the file select (Japan ROM 0xB84CF0, 0x3250 bytes;
USA 0xB7B260, 0x38E0, which English mode puts in its place). So the box's
message may be a picture in that file, picked by the file's own index, and
drawn with the Japanese version's sizes. A lead: the code reads a table of
12-byte entries at Japan 0x80324938 (USA 0x80324998), which looks like
layout. Next: compare the two files' headers and that table, then draw the
box with the USA values. (The paired functions' differing constants need
checking by hand: the recompiler merges functions that fall into each
other, so a pairing can match the wrong code.) Still to check: the area select, the
cutscenes' text, the file select's message box, then a real option on the
launcher or the General tab, and netplay (both players need the same text,
or the string pointer differs).

What was found first:

- The intro's text (func_8004DFF0's drawing loop, from the decomp's
  `Demo_*`) is a list of 16-bit glyph numbers per string, drawn from a font
  texture 32 glyphs wide (8x16 each). Cutscenes have their own renderer
  with several fonts. So English in the Japanese version needs both the USA
  version's strings and its font textures: the Japanese font has no Latin
  glyphs at the numbers the USA strings use.
- The same path through the game (sp.sh, both versions) loads files of the
  same sizes for the stage data (the first 33 loads match), but some files
  differ every time: one of 0x28A0 bytes in the USA version against 0x3D50
  in the Japanese one, loaded before each scene, and one of 0x9620 against
  0x12D30 at the title. These are the likely text and font banks.
- Menus probably draw their words as images, which would be more files to
  take from the USA ROM.

The approach this points to: with both ROMs present, while the Japanese
version runs, load the USA ROM's file in place of each Japanese text or font
file (through the loader hook), where the game reads the file only through
offsets inside it. Each such file has to be checked: one whose layout the
Japanese code reads differently, or which holds addresses, needs a
translation of its own. The text in the game's code segment (the intro's
strings) needs its own replacement.
