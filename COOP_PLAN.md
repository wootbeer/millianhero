# Co-op plan: a second Bomberman, local and online

The game has one player. Co-op adds a second Bomberman with its own controller,
on the same PC (controller 2) or over netplay. Player 1's camera is the only
one; if player 1 leaves, player 2 takes over the camera. Each player picks a
color for their Bomberman and has a name, shown on screen and in the chat.

## How the second Bomberman works: a context swap

The player is `gObjects[0]` (USA `0x80154150`); the game updates it once a
frame in the stage's update (USA `func_80024744`, calling the player update
`func_80087994` at `0x800249A0`; Japan `func_80024544` / `func_80087A24` at
`0x800247A0`), and draws it with `func_80087B1C`. Input reaches the player
through `UpdateActiveController(port)`, which copies one port's buttons and
stick into the "active" controller globals.

Player 2 runs the same update and draw a second time: save player 1's state,
put player 2's in, point the active controller at port 2, run the update (and
later the draw), then swap back. The camera update is kept to player 1.

## What the swap has to cover

`BMH_DEBUG_PLAYER_WRITES=1` (src/game/coop.cpp) records what the player
update changes. In the first stage (USA), moving, jumping and throwing bombs:

| Where | What it seems to be |
|-------|---------------------|
| `0x80154150`... | the player's object slots (gObjects[0..13]) |
| `0x8015FD00`... every `0x150` | bomb objects the player spawns (shared world objects: not swapped) |
| `0x801651A7`, `0x801652A4` | player stats (lives, health, bombs, fire, gems...) |
| `0x8016C298` (2 KB) | to identify |
| `0x8016E087`, `0x8016E0AD` | controller and player flags |
| `0x80177xxx` (~26 KB) | to identify (score, timers, player work areas) |
| `0x8038xxxx` | the loaded form overlay's data |
| `0x801D0000`-`0x80240000` | graphics buffers rebuilt each frame (probably not swapped) |

Each needs sorting into "player 2 gets its own copy", "shared world" or
"player 1 only" (camera, HUD, stage clear, game over).

## Steps

1. Prototype: player 2 on controller 2 runs around a stage (no bombs, no
   damage), drawn as a second Bomberman. This is the risky part.
2. Bombs, damage, items and deaths for player 2; what happens on stage clear
   and game over (player 1's rules).
3. Colors: a color picker per player, the Bomberman model tinted when drawn.
4. Local co-op menu: turn on player 2, controller assignment.
5. Netplay from the other ports (lockstep, deterministic mode, sessions, join
   codes, chat, names). Players in a game share a ROM version, as in PaxDino:
   the USA and Japanese versions' code differs, so they can't play each other
   in lockstep. The server browser tags each game with its host's ROM (USA or
   Japan) and marks the ones matching the ROM loaded here; joining another
   says to load that ROM with Change ROM (PaxDino's PublicGame pal/same_rom).
6. Player 1 leaving: player 2 takes over player 1's camera.
