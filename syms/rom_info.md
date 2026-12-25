# ROM identification

Every supported version is recompiled from its own ROM (their code differs
and sits at different addresses), and one build runs all of them.

| | USA | Europe | Japan |
|---|---|---|---|
| File at the repo root | `Bomberman Hero (USA).z64` | `Bomberman Hero (Europe).z64` | `Bomberman Hero - Mirian Oujo o Sukue! (Japan).z64` |
| Internal name | `BOMBERMAN HERO` | `BOMBERMAN HERO` | `ﾎﾞﾝﾊﾞｰﾏﾝ ﾋｰﾛｰ` (half-width katakana) |
| Game code | `NBDE`, revision 0 | `NBDP`, revision 0 | `NBDJ`, revision 0 |
| Entry point | `0x80000400` | `0x80000400` | `0x80000400` |
| CRC1 / CRC2 | `0x4446FDD6` / `0xE3788208` | `0xD85C4E29` / `0x88E276AF` | `0x67FF12CC` / `0x76BF0212` |
| SHA-1 (`.z64`) | `a36364b7e59351f7551ab351cb3b41ebc4be285b` | `ba1e6a4cc323a83d7c14573c9128ab9f9b60e5f2` | `ae3f4f7c31ddbd14843d9beb932fc5aa21746211` |
| MD5 (`.z64`) | `ef2453bff7ad0c4bfa9ab0bd6324ebf3` | `f79ef0813157880ffbad6199e07579be` | `ee273763c7391458865ff26c7ea0c3f1` |
| XXH3-64 (runtime `rom_hash`) | `0x89134c0e1f16e0f8` | `0x38159eae2fe46910` | `0x15dba9c35901c785` |
| Size | 12 MiB | 12 MiB | 12 MiB |

The European release is the USA one built for 50 Hz TVs: the same code but for
one added check (`0x80023DC0`: a counted-down health value stays at 0) and a
PAL switch (`0x8004A290`, 1 where the USA version has 0) that picks the PAL
video mode and audio for 50 frames a second. Nothing makes up for the 50 Hz, so
it plays 5/6 as fast. Variables below `0x80140000` are 16 bytes on from the USA
version's, those above at the same place.

The game also accepts other dumps of these releases whose header matches
(game code, revision and the header checksums, which cover the boot code):
`src/game/rom_version.cpp`.

## Layout

The same in every version, at different offsets; `tools/segments.py` finds it
from the game's own code and prints it for a ROM.

- **boot**: ROM `0x1000` → `0x80000400`, the entry point. libultra, the game's
  threads and its loader, `func_8000068C` (USA) / `func_80000670` (Japan):
  `(rom, ram, size)`, copying in `0x4000`-byte DMAs. Its code ends before
  rspboot and the microcodes.
- **game**: loaded by the boot code to right after the boot segment's BSS
  (USA ROM `0x4DFF0` → `0x8005BAD0`, Japan `0x4DE90` → `0x8005B970`). Most
  of the game.
- **A overlays** at `0x80280000`, 7 of them: the loader reads their
  `{start, end}` from a table (USA `0x8010CC68`), indexed by a byte (USA
  `0x8016523E`).
- **B overlays** at `0x80330000`, `0x80338000`, `0x8033A000` and
  `0x8033C000`, loaded with constant arguments. The USA version has one the
  Japanese one doesn't (ROM `0x157520`, `0x4E0` bytes).
- In all, 50 code segments in the USA and European versions, 49 in the Japanese one. The
  blocks loaded to `0x80320000`, `0x8032E000` and `0x8024C000` are data.

## Microcode

- Audio: libultra's standard `al` library with its `aspMain` RSP microcode,
  the same text in every version (`0xE20` bytes): USA ROM `0x4A060`, Europe
  `0x4A070`, Japan `0x49F10`. Recompiled by RSPRecomp (`aspMain.*.toml`).
- Graphics: F3DEX-family, drawn by RT64.

## Save

EEPROM 4 Kbit (the game probes and writes the EEPROM through libultra).
