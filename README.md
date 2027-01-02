# Bomberman Hero (1998 N64) Recompiled and Port

You will need the game file from a licensed copy in order to play it.

A native PC and Android port of Bomberman Hero, made by statically
recompiling the N64 game with [N64Recomp](https://github.com/N64Recomp/N64Recomp)
and running it on [N64ModernRuntime](https://github.com/N64Recomp/N64ModernRuntime)
with [RT64](https://github.com/rt64/rt64) for rendering.

Unofficial, and not affiliated with the rights holders. **No game data is
included.** You need your own dump of the game to build or play this.

**Status:** playable, before its first release. Every stage and scene loads and
runs in tests, but nobody has played it from start to finish on this port yet.
The Windows and Android builds need more testing on real devices. See
[PROGRESS.md](PROGRESS.md).

## Features
- Every release of the game, from its own ROM: the USA version, the European
  one and the Japanese one (Mirian Oujo o Sukue!). One install plays any of them.
- Windows, Linux and Android.
- High resolutions and framerates above the game's own, with its own timing
  kept.
- Controller, fully remappable, and keyboard.
- Texture packs: RT64 packs and Rice packs made for emulators. The game's own
  textures can be enhanced without one, too.
- CRT, Scanlines, LCD and xBR screen filters, color looks, and bloom.
- Per-pixel lighting, ambient occlusion, glow from explosions and pickups, field of view, and
  a resolution that adjusts itself to the graphics card.
- SMAA and FXAA, sharpening, smooth textures, vignette, and brightness, contrast,
  gamma and saturation.
- Headphones, echo, deep bass and night mode for the sound.
- Cheats and Hacks tabs: the game's unlocks, and GameShark codes for every
  version.
- Co-op: a second Bomberman, on two controllers or a keyboard and one, with shared or separate
  health, and a color for each player (Co-op tab).
- Netplay: co-op online (Netplay in the launcher). Host or join by a join
  code, the public games list (tagged USA, JP or EU) or an address. The host is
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
  on-screen buttons. Snapdragon devices can use a custom GPU driver such as
  Turnip (Graphics tab, GPU Driver).

The Japanese version can play with the USA version's English text (General tab,
English Text), if both ROMs are installed.

## Game Files
You need your own data file, any supported version:

| ROM | SHA-1 (`.z64`) |
|---|---|
| Bomberman Hero (USA) | `a36364b7e59351f7551ab351cb3b41ebc4be285b` |
| Bomberman Hero (Europe) | `ba1e6a4cc323a83d7c14573c9128ab9f9b60e5f2` |
| Bomberman Hero: Mirian Oujo o Sukue! (Japan) | `ae3f4f7c31ddbd14843d9beb932fc5aa21746211` |

`.z64`, `.n64` and `.v64` dumps all work.

The European version is the USA one made for 50 Hz TVs, so it runs 5/6 as fast,
as it does on a European N64. For the full speed, play the USA version.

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
| `--game us`, `--game eu`, `--game jp` | Start the USA, European or Japanese version straight away (`--game bmh`: whichever is loaded). |
| `--rom <file>` | Load that ROM, as **Load ROM** does, and start it. |
| `--set <tab.setting=value>` | Change a setting and save it, as the menu does. Repeat for more. The tab can be left out when only one tab has the setting. |
| `--fullscreen`, `--windowed` | The window mode. |
| `--netplay` | Open the Netplay screen once the launcher is up. With `--game us`, `eu` or `jp`, for that version (`--host` and `--join` too). |
| `--host` | Host a netplay game at once. |
| `--join <code>` | Join a netplay game by its join code (or `address:port`). |
| `--list-settings` | List every setting, its values and its current value. |
| `--help` | List the options. |

For example, as Steam launch options:
`--game us --fullscreen --set graphics.rr_option=display`.

`--set` covers the General, Graphics, Sound, Co-op, Cheats and Hacks tabs (for
example `--set coop.second_player=on`). The button mappings, the mods and their
settings, and the Netplay screen's name, port and input delay are set in the menus.

On Windows, run it from a command prompt to see `--list-settings` and `--help`.

## Controls
F1 or Esc opens the settings. Change the controls on the Controls tab. The
default layout maps the N64 controller one to one: the stick on the left
stick, A and B on the face buttons, the C buttons on the right stick, Z on the
left trigger.

**Free Camera** (Controls tab, off by default, experimental) turns the camera
with the right stick or the mouse in the on-foot stages, as far as the game's
own C button view goes. Click the stick or the mouse wheel to center it. R does
what C-Down did, and the mouse's left and right buttons are B and R.

**Android:** a controller or a handheld's controls work as above. Back opens
the settings. The on-screen buttons are set on the **Touch** tab.

## Texture Packs
- **RT64 packs** (`.rtz`): install them from the Mods tab. They can be turned on
  and off, and dragged into another order, while the game runs; the higher one
  in the list wins. Like other mods, they're off during netplay.
- **Rice packs** (emulator `hires_texture` packs): Graphics > Texture Packs >
  **Install Pack** adds one from a `.zip`. On a PC you can also put the pack's
  folder in the `texture_packs` folder yourself (**Open Folder**); on Android,
  **Remove Packs** takes the installed ones away. Texture Packs can be turned off there too, before the game starts.

If both kinds of pack replace the same texture, the RT64 one is used.

## Mods
Install mods from the Mods tab. Each version has its own code, so a mod is
made for one version (mod game IDs `bmh_us`, `bmh_eu`, `bmh_jp`).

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
- [libadrenotools](https://github.com/bylaws/libadrenotools) by bylaws, which
  loads custom GPU drivers on Android
- The CRT filter is based on Timothy Lottes' CRT shader, and the LCD filter on
  LCD3x by Gigaherz (both public domain)
- Edge Smoothing uses [SMAA](https://github.com/iryoku/smaa) by Jorge Jimenez,
  Jose I. Echevarria, Belen Masia, Fernando Navarro and Diego Gutierrez (MIT)
- The xBR filter is based on Hyllian's xBR shader (MIT)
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
