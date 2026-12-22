# Co-op plan: a second Bomberman, local and online

The game has one player. Co-op adds a second Bomberman with its own controller,
on the same PC (controller 2) or over netplay. Player 1's camera is the only
one; if player 1 leaves, player 2 takes over the camera. Each player picks a
color for their Bomberman and has a name, shown on screen and in the chat.

## How the second Bomberman works: a context swap

The player is `gObjects[0]` with its arm/wind object `gObjects[1]` (`0x80154150`
in both versions). The stage update (USA `func_80024744`, Japan
`func_80024544`) runs the player update (USA `func_80087994`, Japan
`func_80087A24`) once a frame; the scene draw (USA `func_800821E0`, Japan
`func_800822C0`) draws the player with `func_80087C58` and `func_80087D70`
(Japan `func_80087CE8`, `func_80087E00`). Input reaches the player through
`UpdateActiveController(port)`, which copies one port's buttons and stick into
the "active" controller globals.

Player 2 (src/game/coop.cpp) runs the same update and draws a second time:
save player 1's state, put player 2's in, make port 2 the active controller,
run the update (or a draw), then swap back. The camera follows player 1.

- Player 2 is made by the game's own respawn (USA `func_80088694`, Japan
  `func_80088638`), run in its place with player 1's model slots cleared
  from its copy: it gets its own model and animation slots and heap
  allocations. Copying player 1's instead shares them, and the first
  animation change frees the other player's.
- The swap never touches the heap: swapping heap blocks (the model's pose,
  `0x8038xxxx`) corrupted `malloc`.
- Port 2 is always plugged in (the game looks for controllers only when it
  starts), and the game reads it into its per-port arrays; player 2's input
  comes from there, so netplay's exchanged controller reads carry it.
- A stage's load clears every model slot (`func_80019C84`, Japan
  `func_80019B2C`): player 2 joins again a second into the new stage.
- Leaving frees player 2's model slots (`func_8001A928` in its place).

## What the swap covers

`BMH_DEBUG_PLAYER_WRITES=1` records what the player update changes. In the
first stage (USA), moving, jumping and throwing bombs:

| Where | What it is | Swapped |
|-------|------------|---------|
| `0x80154150`, 2 x `0x150` | the player and its arm/wind object | yes |
| `0x8016523F`, `0x80165244` (Japan `0x80165239`, `0x8016523E`) | bomb and fire power, health | yes |
| `0x801651A0`, `0x40` | the player's ground and physics (`func_80087E14`) | yes |
| `0x80177550` (Japan `0x80177540`) | the player's matrix | yes |
| `0x8015FD00`... every `0x150` | bombs the player throws: world objects | no |
| `0x80165290`... | model and animation slots: each player has its own | no |
| `0x8017F540`, `0x8038xxxx` | heap blocks (each player's own) | no |
| `0x80176600`... | the stage's flags | no |
| `0x801D0000`-`0x80240000` | graphics buffers rebuilt each frame | no |

Bombs are world objects (`gObjects[2..5]`) and their blasts too
(`gObjects[6..13]`), but the bombs' update (`func_8007E454`) moves a carried or
thrown bomb by the player's place, and the collision pass (`func_80021BCC`)
checks every blast against the player. So a bomb taken during player 2's
update is player 2's, and is updated with player 2 swapped in (player 1's set
aside for that); a blast taken while player 2's code runs is player 2's, and
without friendly fire a player touched by the other's blast is untouched again
right after the collision pass. Player 2's collisions and damage are the
game's own, run again with player 2 swapped in.

Lives, gems and score are the game's own, so shared. Health is per player
(Separate) or player 1's copied to player 2 and back around each of player 2's
runs (Shared).

## Steps

1. Done: player 2 on controller 2 runs, jumps and throws bombs in a stage,
   drawn as a second Bomberman (Second Player, Co-op tab), in both
   versions.
2. Done: player 2's own bombs, damage and deaths, Co-op Health (Shared or
   Separate) and Co-op Friendly Fire, and player 2's HUD rows, with the HUD
   at the window's edges in widescreen. Still to check: items player 2
   picks up, stage clear and game over.
3. Done: Player 1 Color and Player 2 Color (Co-op tab). The model's parts
   take their 16-color palettes from segments the player's draw sets; after
   each player's draw, the palettes its parts load are copied into the
   display list (behind a branch over them), the suit's whites and greys
   tinted and the pinks turned to an accent hue, and the segment commands
   pointed at the copies (src/game/player_colors.cpp). Player 2's shadow:
   the shadows' func_8006E1B4 run for it after the game's.
4. The Co-op tab: done with Second Player, Co-op Health, Co-op Friendly Fire
   and the colors. Names come with netplay.
5. Netplay from the other ports (lockstep, deterministic mode, sessions, join
   codes, chat, names). Players in a game share a ROM version, as in PaxDino:
   the USA and Japanese versions' code differs, so they can't play each other
   in lockstep. The server browser tags each game with its host's ROM (USA or
   Japan) and marks the ones matching the ROM loaded here; joining another
   says to load that ROM with Change ROM (PaxDino's PublicGame pal/same_rom).
6. Player 1 leaving: player 2 takes over player 1's camera.
