# Changelog

## [Unreleased]

### Added
- Controls tab: Free Camera (experimental, off by default), to turn the camera with the right stick or the mouse, also
  while moving, with its speeds and Invert Y-Axis and X-Axis. It turns as far as the game's own C button view, on foot
  only. Clicking the stick or the mouse wheel centers it. The mouse's left button is B, its right one R.
- Graphics tab: Screen Filter On, to have the CRT, scanlines, LCD or xBR look on Menus and HUD only, and the 3D
  picture as it is.
- Graphics tab: Shadows (Original, Smooth, Soft). Smooth has clean edges at any resolution, Soft fades out.
- Graphics tab: Show Frame Times, with Show FPS: how long each picture takes, and how many were left out.
- Graphics tab: Texture Enhancement (Off, Smooth, xBR), the game's own textures redrawn at four times their
  resolution, without a pack. Texture packs come first where they have one.
- Graphics tab: Per-Pixel Lighting, for smoother light on round things such as Bomberman's head.
- Graphics tab: Edge Smoothing (FXAA, or the cleaner SMAA), in place of the FXAA switch. FXAA has to be picked again.
- Graphics tab: Ambient Occlusion, soft shading in corners and under things (Off, Low, High).
- Graphics tab: Glow, light from explosions and pickups on what's around them (Off, Low, High).
- Graphics tab: Field of View, 40 to 75 degrees, 50 being the game's own. Netplay always uses 50.
- Sound tab: Even Out Repeated Sounds (on by default), which keeps many of the same sound at once, like a handful
  of gems or a chain of explosions, from getting much louder than one.
- Graphics tab: Resolution goes up to 8x (3x, 4x, 5x, 6x and 8x are new), and Downsampling Quality works with
  each of them, up to 16x in all.
- Graphics tab: Automatic Resolution, which lowers the resolution while the graphics card can't keep up.
- Graphics tab: Calmer Distant Textures, less shimmer in the distance.
- Graphics tab: Color Look (Vivid, Warm, Cool, Cinematic, Muted), and an xBR screen filter.
- A background for the launcher: a slowly drifting starfield with a planet and a moon.
- The launcher has one Start Game and one Netplay for all versions: with more than one ROM loaded, flags under them
  pick the version, and the last pick is remembered. Its title is Millian Hero.
- Graphics tab: Object Draw Distance (Original, Far, Farthest), for items, enemies, trees and other objects to
  appear from further away. The far ones stand still until the game would have made them, so it plays the same.
  Netplay uses the host's setting. Trees come first where there isn't room for everything.
- Graphics tab: Terrain Draw Distance (Original, Far, Farthest), for the stages that end their terrain early in fog.
  The fog moves back with it. Netplay uses the host's setting.
- Graphics tab: Show FPS, how many frames a second reach the screen.
- Graphics tab: Smooth Menus and Smooth HUD, bilinear filtering for just the menus or just the HUD.
- Graphics tab: Texture Filtering (N64 or Smooth), 2D Art and Picture Scaling
  (sharp or smooth menu images and picture), Sharpen, Vignette,
  Brightness, Contrast, Gamma and Saturation. They can be changed
  while playing, and the defaults look as before.
- Sound tab: Headphones, Echo, Deep Bass and Night Mode (quiet sounds louder,
  loud ones quieter), all off by default.
  Deep Bass is a small lift around 80 Hz and leaves the deepest rumble alone,
  which the game has plenty of already.
- Keep Player 2 in View (Co-op tab): Off, Player 2 Stops (at the picture's edge, until player 1 moves the
  camera) or Both Stop (player 1 can't leave player 2 behind either).
- The European version, from its own ROM, with everything the USA version has:
  cheats, hacks, co-op, netplay (tagged EU in the public games) and the
  widescreen HUD and sky. It runs at 50 frames a second, as on a European N64.
- Graphics tab, Texture Packs: Install Pack adds a Rice pack from a .zip, on
  Android too, where there was no way to add one (Remove Packs takes them away).
- Android: a loading screen between Start Game and the first picture, showing
  what the game is waiting for. Not tried on a device yet.
- Android: GPU Driver (Graphics tab), to use a custom driver such as Turnip on
  Snapdragon devices. If a driver doesn't start, the phone's own is used again.
  Not tried on a device yet.
- General tab: English Text (Japanese Version), off by default. The Japanese
  version with the USA version's English text, read from your own USA ROM, so
  both ROMs must be installed. Netplay takes the host's setting.
- Android: netplay, with PCs and other phones. It had no internet access, and
  no keyboard for the join code. A CHAT button at the top of the screen opens
  the chat (Touch tab, Chat Button). Not tried on a device yet.
- Android: the game waits while it's in the background (not in netplay),
  buttons held as the window loses focus are let go, scroll bars are wide
  enough for a finger, compiled graphics are kept between starts, and Share
  log says how the last runs ended.
- A message when the graphics driver stops responding, instead of a crash.
- A double click on a slider puts it back to its default.
- The menus shrink to fit narrow screens: at 4:3 the settings' tabs ran
  together and the close button was cut off.
- Cheats tab: Level Select, both versions, off by default. Every planet, area
  and stage is open on the world map, Gossick included. The save file only
  changes when a stage is cleared.
- Cheats tab: Keep Stats Between Sessions (USA), off by default. Health,
  max health, bomb and fire power and gems are saved with the file and
  come back when it's loaded, as in the Japanese version. Netplay takes
  the host's setting.
- The project: the USA and Japanese versions recompiled from their own ROMs
  into one build, with the launcher, settings, texture packs, screen filters
  and bloom, and the Android build.

- Sound tab: Music Volume and Sound Effects Volume, each player's own in
  netplay.

- Frame Generation (Graphics tab): RT64's interpolation, or Lossless Scaling's
  frame generation from your own Lossless.dll (Vulkan).

- Cheats tab: Unlock Gossick, Slider Race, Golden Bomber, Millian's Treasure
  Hunt and All Other-Dimension Bombs, without changing the save file.
- Hacks tab: GameShark codes as options for both versions (Infinite Lives and
  Health, Extra Gems, Fire and Bomb Power, Score, Moon Jump, Debug Mode, Debug
  and Sound Display, Levitate, High Jump, Test Map), and Slower Gameplay (USA).
- Second Player (Co-op tab, first step of co-op): a second controller joins
  as a second Bomberman, who runs, jumps and throws bombs beside player 1 in
  the stages. Player 1 keeps the camera. Both versions.
- Co-op: player 2's bombs are their own, blasts hurt them, and Co-op Health
  (Co-op tab) chooses Shared or Separate health. Separate: player 2's own
  health row on the HUD, and when it runs out they come back beside player 1
  for a life. Co-op Friendly Fire (Co-op tab, off by default): whether one
  player's blasts hurt the other.
- Player 1 Color and Player 2 Color (Co-op tab): White, Black, Red, Blue,
  Green, Yellow, Aqua, Purple, Orange, Pink, or Custom with a hue, so the two
  Bombermen are told apart. The suit takes the color and the gloves, boots and
  antenna a matching one; the face and belt stay. Player 1's color works with
  one player too. Player 2 has a shadow.
- Netplay (launcher): co-op online for two. The host is player 1 with the
  camera, the joiner player 2; each keeps their own color. Join codes, a
  public games list tagged USA or JP (players need the same ROM), or an
  address. The game plays with the host's Co-op, Cheats and Hacks settings
  and the host's save, which the joiner's PC never writes. Chat (T). If the
  host leaves, the joiner plays on as player 1 with the camera; if the
  joiner leaves, player 2's Bomberman leaves. `--netplay`, `--host` and
  `--join` on the command line, with `--game us` or `--game jp`
  for the version.
- The sky fills the window in widescreen, both versions: it stopped at 4:3,
  with blank sides. The strip along the top and the smeared ends of the wavy
  skies, which a TV's overscan hid, are gone too.
- The HUD at the screen's edges in widescreen, as far as the Graphics tab's
  HUD Ratio allows (Original keeps it in the 4:3 area).

- Controllers SDL doesn't know itself: the community controller list
  (SDL_GameControllerDB) comes with the game. The log names each controller
  found, and says when one can't be used.
- Android: lighter graphics settings on a new install (2x resolution, the
  game's own frame rate, no anti-aliasing), softer bloom, the game's threads
  kept on the fast cores, and the frame rate and slow frames in the log. Not
  tried on a device yet.

### Changed
- The Graphics tab is sorted again, with the newer options next to the ones like them: picture size, framerate,
  camera, edges, textures, light and shadow, menus and HUD, filters, colors.
- The menu's scroll bars are wider and easier to see.
- Fewer in-between pictures are left out when the graphics card only just can't keep up: one that would be a little
  late is now drawn, where it was skipped.
- Less input lag, at every framerate and in every version: a picture is drawn as soon as the game has made it. It
  waited a sixtieth of a second for that, as on the N64.
- **V-Sync** (Graphics): turned off, pictures don't wait for the screen's next refresh. Even less input lag, but the
  picture can tear.
- Faster: each frame of the game's was drawn a second time at the N64's resolution and copied back for the game to
  read, which this game never does. That's gone.
- The renderer sleeps while it waits for the graphics card, where it kept a whole CPU core busy.
- Less graphics and main memory: the launcher's background is freed once a game runs, and so are the pictures kept
  for in-between frames when the framerate is lowered.
- A lighter final step for the picture while every filter and color setting is at its default.

### Fixed
- Big dark strips no longer spin across the picture in the underwater stages with a player color other than white.
  Gloves and boots now get the player's color with every vehicle too, and the vehicles keep their own.
- Above the original framerate, the large fans in Baruda's stage rushed round by an extra quarter turn about twice a
  second. They now turn evenly.
- Free Camera did nothing in Spiral Tower.
- Free Camera's mouse no longer stops working, with the pointer left visible, after closing the menu or coming back
  from another window.
- Ambient Occlusion, and Glow where something glows, no longer crash the game with the framerate at Original.
- The princess's legs are no longer cut off in widescreen in the prison scene's close-up. They were too near the camera
  to be drawn, which a 4:3 picture left out of view.
- With Terrain Draw Distance raised, the fog in stages such as Millian Road stayed nearly where it was, and far objects
  hung in front of it. The fog now moves back as far as the terrain does, and Object Draw Distance goes no further
  than it lets one see.
- Stray lines and bands of color flashed across the picture in stages such as Clown Valley, with Object Draw Distance
  at Far or Farthest. An enemy made from further away could get a speed that isn't a number.
- Black at the picture's edges in widescreen in more story scenes: where Pibot is met after Area 2's boss, in the
  elevator, and in the shaft where Nitros waits.
- A moving texture, such as a conveyor belt's, could have one of its pictures blank and flash each time it came
  round. The renderer threw it away between two uses, while a frame that needed it was waiting to be drawn.
- The icon of an item such as the vest was left of the middle in widescreen.
- Options with many choices, like the player colors, were squeezed onto one line. They go on in the next.
- The base's room in the scene after Area 1 was black at its open side in widescreen, and its desk was cut off at
  the picture's bottom edge.
- The sky shook against the scenery when the camera moved: the renderer put it at whole N64 pixels, several of
  the window's. It's now exactly where the game wants it, and the seams between its copies and rows are gone.
- A bomb's shockwave seemed to be sucked back in at the end, above the original frame rate. The game hides it at
  its largest by making it tiny, and that was drawn as if it shrank.
- The bubbles under water in the intro jumped about, for the same reason: they start over from Bomberman's mouth.
- Black areas at the sides of the intro's control room, sea and sky in widescreen.
- Conveyor belts, rivers, waterfalls and other moving textures are as smooth as
  the rest above the original frame rate. They moved only 30 times a second.
- Bomberman no longer flashes gray for a frame when he turns around, above the
  original frame rate.
- At the end of a stage the score's last digit no longer slides off to the
  right on wide screens.
- The settings are in a more useful order, most used first and like ones
  together. Lossless Scaling is at the bottom of the Graphics tab.
- Walls and ground missing at the sides in widescreen: the game drew only the
  parts of a level nearest the camera, enough for a 4:3 TV. Objects and their
  shadows went missing the same way.
- The settings stuttered while moving over or scrolling a long tab, such as Graphics or Hacks.
- A thin gray line ran through the area's picture on the stage select.
- After a hit, Bomberman was gone for two seconds instead of flashing, as was the health bar's last block on
  hot floors.
- Co-op: player 1 also swung an arm when player 2 threw a bomb. Which bomb is held, kicks, ledges, slopes and the
  idle pose are now each player's own, and a bomb player 2 holds goes when they are knocked out.
- Player 2 jumped back up into the sky several times when dropping into a stage that starts in the air.
- Above the original framerate, player 2's parts could be drawn in between with player 1's when one of them
  wasn't drawn, as when blinking after a hit.
- Thin blue lines around and beside sprites in the menus above the original resolution, as on the stage select.
- Co-op: in stages that start in a narrow place, player 2 came in on top of the walls.
- Co-op: the bomb and fire rows had player 2 on top, the health rows player 1. Player 1 is now first in both.
- Building with game code generated before a pull now stops with what to do. It
  used to build and run, with the changes since then missing (smooth movement,
  co-op). A ROM loaded into the game in the build folder is used to regenerate it.
- Second Player with a keyboard and one controller: the controller was always
  player 1's, so nobody could join. With one controller connected, player 1 now
  plays with the keyboard and the controller joins as player 2 in a stage. Player
  1 Plays With (Co-op tab) chooses the keyboard or a controller; on Android it
  can be the touch controls.
- Framerate, Original: now labelled as the game's own 30. A PC set to it before it
  meant that is moved to Display, once.
- Movement at 60 frames a second and above. The game moves 30 times a second (25 in Europe) but drew
  each picture twice, which was taken for a 60 frames a second game: nothing was added in
  between, so scenery, objects and the intro's snowball skipped. Each picture is now sent once and
  the ones between are made from the real camera and each object's own movement; the sky slides
  with the rest, and fades step with every frame shown. Game speed and bomb times are unchanged.
- Command line: `--set` and `--list-settings` include the Co-op and Hacks tabs.
- **Lost saves with the Max hacks:** a file saved with Bomb Power or Fire Power
  on Max (the Japanese version, or Keep Stats Between Sessions on) showed as NO
  FILE from the next start, and a new game would have replaced it. The saved
  values now stay within the game's limits, and a file this happened to is back.
- Android: the on-screen buttons have C-left, C-up and C-right, to look around.
- Install Pack: a .zip with file names in an old Japanese encoding could close
  the game on Windows.
- White or gray bars beside the title, stage select, score and stage-end
  screens in widescreen: they're black now.
- RT64 texture packs (`.rtz`) installed but never loaded or showed in the Mods
  tab. They now load, and can be turned on and off and reordered while playing.
- Rice texture packs: a picture split into a color file (`_rgb.png`) and a
  transparency file (`_a.png`) is put together. Either one was used alone.
- Security: installing a mod zip could write files outside the `mods` folder. Only the file
  names in the zip are used now, so zips with their mods in a folder install too.
- Linux: Exit ended in a crash on systems without a D-Bus session.
- A netplay session left every mod turned off afterwards.
- Windows: a file in the mods folder whose name has characters outside the PC's
  language, such as Japanese on an English PC, could stop the game from starting.
- Netplay server: players on IPv6 shared one limit on new public games, so only
  three of them could list a game every 10 minutes. Needs a `wrangler deploy`.
- Turning Level Select off during a stage it had opened could leave you on a
  stage select that ignored every button.
- A crash as a stage, menu or scene started, when a frame was slow to draw:
  the game loaded the new files over models the renderer was still reading.
  A slow frame at the end of a scene could also stop the game in the next one,
  on a blank screen or halfway through a fade.
- Windows: with display scaling above 100%, the picture came out bigger than
  the window and cropped.
- Netplay between a PC and a phone: the two could round the stick differently
  and fall out of step. Both now work it out the same way.
- Android: a crash with older Qualcomm drivers, as a rendered frame was copied
  back to the console's memory (seen in the owner's other ports).
- Hacks: Moon Jump did nothing. Its GameShark code tests the controller's
  bytes in a buffer this port never fills; it now tests the game's own copy
  of the buttons, in both versions. The Japanese codes for Debug Mode, Debug
  Display, Sound Display, Levitate and High Jump were checked against the
  matching Japanese code.
- Co-op tab: each Custom Hue slider shows only while that player's color is
  Custom.
- Co-op: when a Power Gear changes player 1's form mid-stage, player 2
  changes with them, coming back beside player 1.
- Co-op: player 2 couldn't pick up items (or touch objects) that were
  already touching another object, such as items side by side.
- Hacks: Test Map crashed when the file was past Planet 1's first area, and
  its 7B, 7C and 7E maps loaded the blank one.
- Co-op: player 2 coming back after being knocked out reset the keys and
  items found in the stage and player 1's special bombs. Special bombs and
  powers (salt, ice, remote, the suit, the glove) are now each player's own.
- A crash in the story scene that opens a new area (the Bomber Marine
  briefing): loading its data dropped its code, loaded just before.
- Crackling audio: the game kept only a few milliseconds of sound queued,
  less than the sound device takes at a time, so it played short gaps.
