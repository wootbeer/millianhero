# Bomberman Hero (1998 N64) Recompiled and Port

You will need the game file from a licensed copy in order to play it.

A native PC and Android port of Bomberman Hero, made by statically
recompiling the N64 game with [N64Recomp](https://github.com/N64Recomp/N64Recomp)
and running it on [N64ModernRuntime](https://github.com/N64Recomp/N64ModernRuntime)
with [RT64](https://github.com/rt64/rt64) for rendering.

Unofficial, and not affiliated with the rights holders. **No game data is
included.** You need your own dump of the game to build or play this.

**Status: early work.** Both versions recompile and build; the game hasn't
been played through on it yet. See [STATUS.md](STATUS.md).

## Features
- Every release of the game, from its own ROM: the USA version and the
  Japanese one (Mirian Oujo o Sukue!). One install plays any of them.
- Windows, Linux and Android.
- High resolutions and framerates above 30 fps, with the game's own timing
  kept (planned: STATUS.md).
- Controller, fully remappable, and keyboard.
- Texture packs: RT64 packs and Rice packs made for emulators.
- CRT, Scanlines and LCD screen filters, and bloom.
- Cheats and Hacks tabs: the game's unlocks, and GameShark codes for both
  versions.
- Co-op: a second Bomberman on a second controller, with shared or separate
  health, and a color for each player (Co-op tab).
- Netplay: co-op online (Netplay in the launcher). Host or join by a join
  code, the public games list (tagged USA or JP) or an address. The host is
  player 1 and has the camera; if the host leaves, the other player takes it
  over. The session plays with the host's settings and save. Chat with T.
- The HUD at the screen's edges in widescreen, and the sky all the way across.
- Lossless Scaling frame generation (2x to 4x), with your own copy of
  Lossless Scaling's `Lossless.dll` (Graphics tab, Load Lossless.dll).
- Add to Steam from the launcher.
- Portable: settings, saves and mods stay in the game's folder.
- Command line options to start straight into the game, load a ROM or change
  any setting (see Command line).
- Android: plays with a controller or a handheld's own controls, and
  on-screen buttons.

The Japanese version can play with the USA version's English text (General tab,
English Text), if both ROMs are installed.

## Game Files
You need your own data file, any supported version:

| ROM | SHA-1 (`.z64`) |
|---|---|
| Bomberman Hero (USA) | `a36364b7e59351f7551ab351cb3b41ebc4be285b` |
| Bomberman Hero: Mirian Oujo o Sukue! (Japan) | `ae3f4f7c31ddbd14843d9beb932fc5aa21746211` |

`.z64`, `.n64` and `.v64` dumps all work. The European version isn't
supported yet.

Start the game, pick **Load ROM** and select your file. It only has to be
done once. You can keep one ROM of each version, each with its own saves, and
pick one with **Start Game**. **Change ROM** swaps one out.

Settings, saves and mods are kept in the game's own folder (it's portable):
a new install puts a `portable.txt` there on first start. Delete it to keep
them in your user folder instead (`%LOCALAPPDATA%\millianhero` on Windows,
`~/.config/millianhero` on Linux).

## Download
No release yet. Once there is one, it'll be on the
[Releases](https://github.com/wootbeer/millianhero/releases) page.

## Command line

| Option | What it does |
|---|---|
| `--game us`, `--game jp` | Start the USA or Japanese version straight away (`--game bmh`: whichever is loaded). |
| `--rom <file>` | Load that ROM, as **Load ROM** does, and start it. |
| `--set <tab.setting=value>` | Change a setting and save it, as the menu does. Repeat for more. The tab can be left out when only one tab has the setting. |
| `--fullscreen`, `--windowed` | The window mode. |
| `--netplay` | Open the Netplay screen once the launcher is up. With `--game us` or `--game jp`, for that version (`--host` and `--join` too). |
| `--host` | Host a netplay game at once. |
| `--join <code>` | Join a netplay game by its join code (or `address:port`). |
| `--list-settings` | List every setting, its values and its current value. |
| `--help` | List the options. |

For example, as Steam launch options:
`--game us --fullscreen --set graphics.rr_option=display`.
On Windows, run it from a command prompt to see `--list-settings` and `--help`.

## Controls
F1 or Esc opens the settings. Change the controls on the Controls tab. The
default layout maps the N64 controller one to one: the stick on the left
stick, A and B on the face buttons, the C buttons on the right stick, Z on the
left trigger.

**Android:** a controller or a handheld's controls work as above. Back opens
the settings. The on-screen buttons are set on the **Touch** tab.

## Texture Packs
- **RT64 packs** (`.rtz`): install them from the Mods tab. They can be turned on
  and off, and dragged into another order, while the game runs; the higher one
  in the list wins. Like other mods, they're off during netplay.
- **Rice packs** (emulator `hires_texture` packs): put the pack's folder in the
  `texture_packs` folder. Graphics > Texture Packs > **Open Folder** opens it.
  Texture Packs can be turned off there too, before the game starts.

If both kinds of pack replace the same texture, the RT64 one is used.

## Mods
Install mods from the Mods tab. Each version has its own code, so a mod is
made for one version (mod game IDs `bmh_us`, `bmh_jp`).

## Issues
- Please see the "Issues" section in GitHub. Screenshots or a short video
  help a lot.
- If the game crashes, attach `crash_log.txt` from the game's folder.

## Changes
See [CHANGELOG.md](CHANGELOG.md).

## Building
See [BUILDING.md](BUILDING.md), and [android/README.md](android/README.md) for
Android.

## Credits
- [N64Recomp and N64ModernRuntime](https://github.com/N64Recomp) by Mr-Wiseguy
  and contributors, which this port is built with
- [RT64](https://github.com/rt64/rt64) by Dario and contributors, the renderer
- [RecompFrontend](https://github.com/N64Recomp/RecompFrontend) by the N64Recomp
  contributors, the launcher and input layer
- The CRT filter is based on Timothy Lottes' CRT shader, and the LCD filter on
  LCD3x by Gigaherz (both public domain)
- The Rice texture pack hashing follows RT64's texture_hasher, based on
  GlideN64 and Rice Video (GPL)
- [spimdisasm and rabbitizer](https://github.com/Decompollaborate) for finding
  function boundaries, and [n64sym](https://github.com/shygoo/n64sym) by shygoo
  for identifying the N64 SDK's functions
- The menus use [Exo 2](https://github.com/googlefonts/Exo-2.0) (SIL Open Font
  License 1.1)

## License
The project's own code is GPL-3.0; see [COPYING](COPYING). The game itself
remains the property of its rights holders.
