# Changelog

## [Unreleased]

### Added
- The project: the USA and Japanese versions recompiled from their own ROMs
  into one build, with the launcher, settings, texture packs, screen filters
  and bloom, and the Android build.

- Frame Generation (Graphics tab): RT64's interpolation, or Lossless Scaling's
  frame generation from your own Lossless.dll (Vulkan).

### Fixed
- Crackling audio: the game kept only a few milliseconds of sound queued,
  less than the sound device takes at a time, so it played short gaps.
