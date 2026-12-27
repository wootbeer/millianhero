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
| `0x8016E100` (Japan `0x8016E09C`) and about 40 more, listed in coop.cpp | the bomb being held, kicks, ledges, slopes, idle time | yes |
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
   at the window's edges in widescreen. Stage clear checked: player 2
   reaching the exit clears the stage, and joins again in the next one,
   in the flying stages too, and a game over and Continue (online, USA).
   Items (func_80022B54): bomb and fire power, health and the special
   bombs and powers (salt, ice, remote, the suit, the see-through item,
   the glove) are each player's own; gems, lives, max health, keys and the
   story items are shared. Player 2 coming back mid-stage no longer resets
   the keys and items found, or player 1's special bombs: the respawn it
   runs resets those (func_80087E14), and they're put back
   (BMH_DEBUG_DOWN=<updates>, a USA test hook, checks it online).
   Player 2 picked up nothing that was already touching another object
   that frame (items side by side, an item by a wall): its collision pass
   reran after the game had linked those, and the game skips a linked
   object. Its pass now starts as player 1's does, with every object's
   contact set aside, and only objects touching player 2 keep the new
   links. Checked online on the Test Map's All Items map: player 2 picks
   up bomb and fire power, each special bomb and a 1-Up.
3. Done: Player 1 Color and Player 2 Color (Co-op tab). The model's parts
   take their 16-color palettes from segments the player's draw sets; after
   each player's draw, the palettes its parts load are copied into the
   display list (behind a branch over them), the suit's whites and greys
   tinted and the pinks turned to an accent hue, and the segment commands
   pointed at the copies (src/game/player_colors.cpp). Player 2's shadow:
   the shadows' func_8006E1B4 run for it after the game's.
4. Done: the Co-op tab, with Second Player, Co-op Health, Co-op Friendly
   Fire and the colors. Names are netplay's (the Netplay screen).
5. Done: netplay, from PaxDino's (src/main/netplay.cpp): lockstep over UDP,
   each PC running the whole game in the runtime's deterministic mode, the
   two players' controller reads swapped each sweep. The host is player 1,
   the joiner player 2. Join codes and the public list come from the
   matchmaker (tools/matchmaker); the list tags each game USA or JP, and
   players on different ROMs are refused with a message saying which ROM the
   host has. The session uses the host's Co-op and Cheats/Hacks settings
   (src/main/coop_config.cpp's SharedSettings) and the host's save, sent to
   the joiner before the start and never written on the joiner's PC
   (src/main/session_save.cpp, N64ModernRuntime 0005). Each player keeps
   their own color (the host's Player 1 Color, the joiner's Player 1 Color,
   or their Player 2 Color if that's taken). RDRAM is hashed every 120 reads
   to catch a desync (src/game/sync_test.cpp; the threads' host pointers
   are left out, N64ModernRuntime 0006). Chat: T.
   What a peer sends is checked before it's used:
   - The save: only one shaped like the game's own is played. Each file
     needs its tag, checksum and every value in the game's ranges
     (func_80025A1C's checks, plus the upper half of each stage byte, which
     that check means to test and doesn't). A file or global block that
     fails is blanked (an empty file) on both PCs, and the host's save file
     is then left as it was (src/main/session_save.cpp). Joiners never send
     a save.
   - Chat: printable ASCII only, 255 characters at most, a few lines a
     second at most, each line once.
   - Nicknames (letters, digits and a little punctuation, 12 at most), lobby
     names and version labels: filtered the same way. The menus also escape
     all text, so none of it can add UI elements.
   - Packets: wrong size, magic or build dropped; controller reads only for
     the next few hundred sweeps, sticks clamped; settings and colors
     clamped to values the game has; save chunks only the one expected, its
     hash checked, and answered at most every 20 ms.
   The game's memory sits in a 4 GB block the runtime reserves, with all
   but its 8 MB inaccessible, so even a value that slipped through could at
   worst crash the game, not reach the rest of the PC.
   Tested on one PC with two instances: USA and Japanese sessions stayed
   identical frame for frame over several minutes, with both Bombermen
   playing.
6. Done: the host leaving. The joiner plays on alone; their Bomberman takes
   player 1's place (the camera and the HUD's first row) in their color. The
   joiner leaving: player 2's Bomberman leaves the host's game.

Checked online (USA): player 2 clears a stage (BMH_DEBUG_CLEAR=<updates>:2,
a test hook) and joins again in the next, in the flying stages too, with
both games the same through two stages, the scenes and the maps between;
and a game over (BMH_DEBUG_DIE=<updates>), its Continue and the way back
to the stage, the same on both; and player 2 knocked out and back
mid-stage with player 1's keys and special bombs kept; and player 2
picking up items (the Test Map's All Items map, BMH_DEBUG_COOP_POS logs
what it touches); and the vehicle stages: player 2 joins in each form
(18 levels checked online with BMH_DEBUG_LEVEL, all in sync), and when a
Power Gear changes the form mid-stage player 2 comes back beside player 1
in the new one, so it never runs on another form's code (BMH_DEBUG_FORM,
a USA test hook). The Co-op tab was checked on screen: its options save,
and both players' colors (a preset and a custom hue) show in play.

Keep Player 2 in View (Co-op tab; `hold_stick` and what's around it in src/game/coop.cpp): each
update, player 2's stick is held back if it would have them stop outside the picture, from their
speed and the game's braking (1.5 slower each update, from 18 at most). With Both Stop, player 1's
is too, by how much the camera has been following them (mostly one to one; some look up to 250
ahead sideways). Someone too far out anyway (the camera turned, a fall) holds nobody back. The
camera is the game's own (eye 0x8016E14C, target 0x8016E140, up 0x8016E164, 50 degrees high, in
every version); netplay uses 4:3, as the players' windows differ. On foot only.
BMH_DEBUG_COOP_POS logs the room left to each edge.
