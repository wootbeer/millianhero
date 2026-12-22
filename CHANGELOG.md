# Changelog

## [Unreleased]

### Added
- The project: the USA and Japanese versions recompiled from their own ROMs
  into one build, with the launcher, settings, texture packs, screen filters
  and bloom, and the Android build.

- Frame Generation (Graphics tab): RT64's interpolation, or Lossless Scaling's
  frame generation from your own Lossless.dll (Vulkan).

- Cheats tab: Unlock Gossick, Slider Race, Golden Bomber, Millian's Treasure
  Hunt and All Other-Dimension Bombs, without changing the save file.
- Hacks tab: GameShark codes as options for both versions (Infinite Lives and
  Health, Extra Gems, Fire and Bomb Power, Score, Moon Jump, Debug Mode, Debug
  and Sound Display, Levitate, High Jump, Test Map), and Slower Gameplay (USA).
- Second Player (General tab, first step of co-op): a second controller joins
  as a second Bomberman, who runs, jumps and throws bombs beside player 1 in
  the stages. Player 1 keeps the camera. Both versions.
- Co-op: player 2's bombs are their own, blasts hurt them, and Co-op Health
  (General tab) chooses Shared or Separate health. Separate: player 2's own
  health row on the HUD, and when it runs out they come back beside player 1
  for a life. Co-op Friendly Fire (General tab, off by default): whether one
  player's blasts hurt the other.
- The HUD at the screen's edges in widescreen, as far as the Graphics tab's
  HUD Ratio allows (Original keeps it in the 4:3 area).

### Fixed
- Crackling audio: the game kept only a few milliseconds of sound queued,
  less than the sound device takes at a time, so it played short gaps.
