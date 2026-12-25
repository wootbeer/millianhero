# Building Guide

You need your own copy of the game, any supported version (`syms/rom_info.md`):

| Version | File name at the repo root |
|---|---|
| USA | `Bomberman Hero (USA).z64` |
| Europe | `Bomberman Hero (Europe).z64` |
| Japan (Mirian Oujo o Sukue!) | `Bomberman Hero - Mirian Oujo o Sukue! (Japan).z64` |

Each version's code is recompiled from its own ROM, locally, and is never
committed to this repository. One build plays every version it was built with:
put in the ROMs of the versions you want.

## 1. Clone with submodules

```bash
git clone --recurse-submodules https://github.com/wootbeer/millianhero.git
# if you forgot --recurse-submodules:
git submodule update --init --recursive
```

This pulls in `lib/N64ModernRuntime`, `lib/RecompFrontend` and `lib/rt64`
(plus their nested submodules), several hundred MB in all. `lib-patches/`
carries this project's fixes to them, applied when you configure.

## 2. Install dependencies

### Windows

- Visual Studio 2022 with the "Desktop development with C++" workload,
  including the "C++ Clang Compiler for Windows" and "C++ CMake tools for
  Windows" components.

### Linux (Ubuntu/Debian)

```bash
sudo apt-get install cmake ninja-build libsdl2-dev libdbus-1-dev libvulkan-dev lld llvm clang
```

## 3. Put the ROMs in place

Place each ROM at the repo root under the name in the table above. The
recompilers read them from there (`bmh.us.toml`, `bmh.eu.toml`,
`bmh.jp.toml`, `aspMain.*.toml`).

They must be big-endian `.z64` (header bytes `80 37 12 40`). To convert a
`.n64` or `.v64` dump, check it, and see which name it needs:

```bash
python3 tools/normalize_rom.py "your dump.n64" "Bomberman Hero (USA).z64"
```

The game itself asks for a ROM on first launch (`.z64`, `.n64` or `.v64`)
and accepts any version this build was made with.

## 4. Configure, generate the recompiled code, build

Configuring applies this project's fixes to the submodules (`lib-patches/`).
One of them changes the code N64Recomp generates (division by zero), so the
game code must be generated with the N64Recomp this build makes, not one
built from the submodule on its own. Generating writes
`RecompiledFuncs/<version>/` (gitignored); after this first time, the build
reruns N64Recomp by itself whenever a version's `.toml`, its symbol file or an
N64Recomp fix changes. The build also generates the RSP audio microcode
(`rsp/`) from whichever ROM is there. Run N64Recomp once for each version
whose ROM you have.

**Linux:**

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build build --target N64RecompCLI -j$(nproc)
./build/N64Recomp bmh.us.toml
./build/N64Recomp bmh.eu.toml
./build/N64Recomp bmh.jp.toml
cmake -S . -B build    # again, now that RecompiledFuncs/ exists
cmake --build build --target BombermanHeroRecompiled -j$(nproc)
./build/BombermanHeroRecompiled
```

**Windows** (in a Developer PowerShell for VS 2022, x64; the Start menu's one
is 32-bit, so switch it first):

```powershell
& "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64
cd C:\path\to\millianhero
$env:BMH_CLANGCL = "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\Llvm\x64\bin\clang-cl.exe"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER="$env:BMH_CLANGCL" -DCMAKE_CXX_COMPILER="$env:BMH_CLANGCL"
cmake --build build --target N64RecompCLI
.\build\N64Recomp.exe bmh.us.toml
.\build\N64Recomp.exe bmh.eu.toml
.\build\N64Recomp.exe bmh.jp.toml
cmake -S . -B build
cmake --build build --target BombermanHeroRecompiled
.\build\BombermanHeroRecompiled.exe
```

The game finds `assets/` in the working folder, next to the exe, or one folder
up (so `build/BombermanHeroRecompiled` also starts on its own, e.g. by
double-clicking). `--game us`, `eu` or `jp` skips the launcher
(`--game bmh`: whichever is loaded).

## Package a release

**Windows:**

```powershell
Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass
.\tools\package-windows.ps1 -Version 0.2.1
```

Runs from any PowerShell (it sets up Visual Studio's x64 environment
itself), builds Release in `build-release\` so your normal `build\` is left
alone, and writes `dist\BombermanHeroRecompiled-<version>-windows.zip` with the exe,
its DLLs (with the Visual C++ runtime from your Visual Studio, so players don't
need it installed), `assets\`, README and licenses. The steps above must be done first.

**Linux** (experimental):

```bash
tools/package-linux.sh 0.2.1
```

Builds Release in `build-release-linux/` and writes
`dist/BombermanHeroRecompiled-<version>-linux-x86_64.tar.gz`: the binary, a
`BombermanHeroRecompiled.sh` launcher that runs it from its own folder, the assets,
README and licenses. SDL2, D-Bus, FreeType and Vulkan come from the system, and
the ROM picker is the desktop's own (xdg-desktop-portal).

## Regenerating the symbol files

`BMHSyms/bmh.<version>.syms.toml` are generated; don't edit them by hand. To
rebuild one (needs `pip install rabbitizer spimdisasm`):

```bash
python3 tools/run_spimdisasm.py "Bomberman Hero (USA).z64" syms/spimdisasm/us
python3 tools/gen_syms_toml.py "Bomberman Hero (USA).z64" syms/spimdisasm/us syms/n64sym_us.txt BMHSyms/bmh.us.syms.toml
```

and the same with the other ROMs (`eu` and `bmh.eu.syms.toml`, `jp` and
`bmh.jp.syms.toml`). The code
segments are found from the game's own loader (`tools/segments.py`, which
prints them when run on a ROM). `run_spimdisasm.py` skips segments whose
`.csv` is already there; delete one to rescan it. `syms/n64sym_*.txt` are the
libultra functions n64sym (github.com/shygoo/n64sym) found in each version's
RAM image (`tools/ram_image.py`); they keep their names, so the runtime's own
versions of them are used. Hand corrections go in the `OVERRIDES` table in
`tools/gen_syms_toml.py`, and libultra functions n64sym misses in `EXTRA_NAMES`
there (STATUS.md round 2 has why that matters).

`tools/match_versions.py` lines up the code of two ROMs and says where an
address of one is in the other; the European hooks were placed with it.

## Debugging

`BMH_DEBUG_INPUT` plays a controller script, to test without a controller
(include/bmh_debug_log.h). For example, on the USA version, to skip the intro,
press Start on the title and open Options:

```bash
BMH_DEBUG_INPUT="5000:1000:150;6500:1000:150;8000:1000:150;B69820@1500:1000:150;153B70@2500:0:150:0:-100;153B70@3100:0:150:0:-100;153B70@3700:0:150:0:-100;153B70@4300:0:150:0:-100;153B70@5200:8000:150"
```


`BMH_DEBUG_INPUT2` is the same for controller 2 (Second Player), and
`BMH_COOP=1` adds the second Bomberman without the Second Player option (a
larger number makes it leave after that many stage updates;
src/game/coop.cpp).

- `BMH_DEBUG_LOG=1` in the environment prints each segment the game loads and
  a running frame count to the console (or `log.txt`).
- `python3 tools/find_spin_loops.py <rom> BMHSyms/bmh.<version>.syms.toml`
  lists the loops in the game's code that poll memory with no OS call.
