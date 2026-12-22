"""Code segments of Bomberman Hero, found from the game's own code.

    python3 tools/segments.py <rom.z64>     # print the segment list

Every version is laid out the same way, at different addresses (STATUS.md
round 1), so nothing here is a hard-coded address list: each version's
segments are worked out from its ROM.

- boot: IPL3 loads ROM 0x1000 to the entry point. The entry stub clears the
  BSS (lui/addiu $t0 = BSS start) and jumps to the real start; everything
  from the entry point to the BSS start is the boot segment.
- the loader: one function copies (rom, ram, size) from ROM in 0x4000-byte
  DMAs. The boot segment calls it with constant arguments for the game
  segment (loaded right after the boot segment's ROM, at its own address) and
  for every stage and boss overlay (shared addresses 0x8032E000-0x8033C000,
  and 0x80320000).
- a second group of overlays shares 0x80280000: the game segment loads one
  by index from a table of {rom start, rom end} pairs.
- the same loader also copies data (graphics, tables); those blocks are
  loaded to data addresses and never show up here.

Each segment's text size: code is followed by its data. The text is walked
function by function until something that isn't one (text_size).
"""
import struct
import sys
from collections import Counter

import rabbitizer

ENTRY_ROM = 0x1000

LOADS = (0x20, 0x21, 0x23, 0x24, 0x25, 0x22, 0x26, 0x27, 0x37, 0x31, 0x35)  # lb lh lw lbu lhu lwl lwr lwu ld lwc1 ldc1
STORES = (0x28, 0x29, 0x2B, 0x2A, 0x2E, 0x3F, 0x39, 0x3D)  # sb sh sw swl swr sd swc1 sdc1
BRANCHES = (0x01, 0x04, 0x05, 0x06, 0x07, 0x14, 0x15, 0x16, 0x17, 0x02, 0x03, 0x11)


def word(rom, off):
    return struct.unpack(">I", rom[off:off + 4])[0]


def s16(x):
    return x - 0x10000 if x & 0x8000 else x


def header(rom):
    return dict(entry=word(rom, 0x8), game_code=rom[0x3B:0x3F].decode("ascii", "replace"),
                revision=rom[0x3F])


def boot_segment(rom):
    entry = header(rom)["entry"]
    w0, w1 = word(rom, ENTRY_ROM), word(rom, ENTRY_ROM + 4)
    if w0 >> 16 != 0x3C08 or w1 >> 16 != 0x2508:
        raise ValueError("unexpected entry point code")
    bss = ((w0 & 0xFFFF) << 16) + s16(w1 & 0xFFFF)
    return dict(name="boot", rom=ENTRY_ROM, vram=entry, size=bss - entry)


def constant_calls(rom, start, end, vram):
    """(call vram, target, a0, a1, a2, a0 table) for every jal in [start, end):
    the argument registers' constant values (or None) from a straight-line
    walk. a0 table: when a0 came from `lui a0, hi; addu a0, a0, index;
    lw a0, lo(a0)`, the table's address."""
    regs = {}
    hi_base = {}
    a0_table = None
    out = []
    pending = None
    for off in range(start, end, 4):
        w = word(rom, off)
        op, rs, rt, rd, imm, fn = w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31, w & 0xFFFF, w & 63
        pc = vram + off - start

        def g(r):
            return 0 if r == 0 else regs.get(r)

        if op == 0x0F:  # lui
            regs[rt] = (imm << 16) & 0xFFFFFFFF
            hi_base.pop(rt, None)
        elif op == 0x09:  # addiu
            v = g(rs)
            regs[rt] = None if v is None else (v + s16(imm)) & 0xFFFFFFFF
        elif op == 0x0D:  # ori
            v = g(rs)
            regs[rt] = None if v is None else v | imm
        elif op == 0 and fn in (0x21, 0x25, 0x23):  # addu, or, subu
            a, b = g(rs), g(rt)
            if a is None or b is None:
                base = a if a is not None else b
                if fn == 0x21 and base is not None and base & 0xFFFF == 0:
                    hi_base[rd] = base  # lui + index: a table lookup follows
                else:
                    hi_base.pop(rd, None)
                regs[rd] = None
            elif fn == 0x21:
                regs[rd] = (a + b) & 0xFFFFFFFF
            elif fn == 0x25:
                regs[rd] = a | b
            else:
                regs[rd] = (a - b) & 0xFFFFFFFF
        elif op == 0x23 and rs in hi_base:  # lw rt, lo(rs): a table read
            if rt == 4:
                a0_table = (hi_base[rs] + s16(imm)) & 0xFFFFFFFF
            regs[rt] = None
            hi_base.pop(rt, None)
        elif op == 3:  # jal
            pending = ("jal", ((w & 0x3FFFFFF) << 2) | (pc & 0xF0000000), pc)
            continue
        elif op == 0 and fn == 8:  # jr
            pending = ("end", None, pc)
            continue
        else:
            if op in LOADS or op in (0x08, 0x0A, 0x0B, 0x0C, 0x0E):
                regs[rt] = None
                hi_base.pop(rt, None)
                if rt == 4:
                    a0_table = None
            elif op == 0:
                regs[rd] = None
                hi_base.pop(rd, None)
        if pending:
            if pending[0] == "jal":
                out.append((pending[2], pending[1], g(4), g(5), g(6), a0_table))
                for r in list(range(1, 16)) + [24, 25, 31]:
                    regs[r] = None
            else:
                regs = {}
            hi_base = {}
            a0_table = None
            pending = None
    return out


def is_load_call(a0, a1, a2, rom_size):
    return (a0 is not None and a1 is not None and a2 is not None and 0x1000 <= a0 < rom_size
            and 0x80000000 <= a1 < 0x80800000 and 0 < a2 < 0x200000 and a0 + a2 <= rom_size)


def find_loader(rom, boot):
    calls = constant_calls(rom, boot["rom"], boot["rom"] + boot["size"], boot["vram"])
    c = Counter(t for _, t, a0, a1, a2, _t in calls if is_load_call(a0, a1, a2, len(rom)))
    return c.most_common(1)[0][0], calls


def text_size(rom, rom_start, vram, size, outside_targets=()):
    """The size of the code at the start of a segment, walking it function by
    function: a function runs to a `jr $ra` (or `eret`) with no branch past it,
    and the next one starts right after (or after nop padding) if something
    calls it (a jal anywhere in the segment), it opens a stack frame, it is
    an empty function, or a word in the segment points to it and it decodes
    as code up to a return. The
    first thing that is neither, past the last address anything calls or
    points to as a function, is the start of the data. outside_targets: calls
    into this segment from other segments."""
    end = vram + size
    targets = {t for t in outside_targets if vram <= t < end}
    for off in range(0, size, 4):
        w = word(rom, rom_start + off)
        if w >> 26 == 3:
            t = ((w & 0x3FFFFFF) << 2) | (vram & 0xF0000000)
            if vram <= t < end:
                targets.add(t)

    def at(v):
        return word(rom, rom_start + v - vram)

    # function pointers: lui + addiu to an address that opens a stack frame
    hi = {}
    for off in range(0, size, 4):
        w = word(rom, rom_start + off)
        op, rs, rt, imm = w >> 26, (w >> 21) & 31, (w >> 16) & 31, w & 0xFFFF
        if op == 0x0F:
            hi[rt] = imm << 16
        elif op == 0x09 and rs in hi:
            t = (hi[rs] + s16(imm)) & 0xFFFFFFFF
            if vram <= t < end and t & 3 == 0:
                tw = at(t)
                if tw >> 16 == 0x27BD and tw & 0x8000:
                    targets.add(t)
    last_target = max(targets) if targets else vram - 4

    # pointers stored as words in the segment (tables of functions)
    word_ptrs = set()
    for off in range(0, size, 4):
        w = word(rom, rom_start + off)
        if vram <= w < end and w & 3 == 0:
            word_ptrs.add(w)

    def valid_code_to_return(v):
        while v < end and v < vram + size:
            w = at(v)
            if not rabbitizer.Instruction(w, v).isValid():
                return False
            if w == 0x03E00008:
                return True
            v += 4
        return False

    def starts_function(v):
        w = at(v)
        # called, opens a stack frame, or an empty function (jr $ra; nop:
        # stubs reached through tables)
        return (v in targets or (w >> 16 == 0x27BD and w & 0x8000)
                or (w == 0x03E00008 and at(v + 4) == 0 and v + 8 <= end)
                or (v in word_ptrs and valid_code_to_return(v)))

    v = vram
    text_end = vram
    while v < end and (v <= last_target or starts_function(v)):
        furthest = v
        while v < end:
            w = at(v)
            op = w >> 26
            if op in (0x04, 0x05, 0x06, 0x07, 0x14, 0x15, 0x16, 0x17) or op == 0x01 or (op == 0x11 and (w >> 21) & 31 == 8):
                furthest = max(furthest, v + 4 + (s16(w & 0xFFFF) << 2))
            elif op == 2:  # j inside the function
                t = ((w & 0x3FFFFFF) << 2) | (v & 0xF0000000)
                if v < t < end:
                    furthest = max(furthest, t)
            if (w == 0x03E00008 or w == 0x42000018) and furthest <= v + 4:
                v += 4 if w == 0x42000018 else 8
                break
            v += 4
        text_end = v
        while v < end and at(v) == 0:
            v += 4
    return text_end - vram


def table_overlays(rom, game, loader):
    """Overlays loaded through a {rom start, rom end} table: the loader called
    with a constant ram address and a0 read from the table."""
    found = []
    for pc, target, a0, a1, a2, tbl in constant_calls(rom, game["rom"], game["rom"] + game["size"], game["vram"]):
        if target != loader or a1 is None or tbl is None or not (0x80000000 <= a1 < 0x80800000):
            continue
        if not (game["vram"] <= tbl < game["vram"] + game["size"]):
            continue
        p = game["rom"] + tbl - game["vram"]
        prev_end = None
        while True:
            s, e = word(rom, p), word(rom, p + 4)
            if not (0x1000 <= s < e <= len(rom)) or (prev_end is not None and s != prev_end):
                break
            if (s, e, a1) not in found:
                found.append((s, e, a1))
            prev_end = e
            p += 8
    return found


def segments(rom):
    """Code segments, each a dict: name, rom, vram, size (text and data in
    ROM), text. Also returns the loader's address."""
    boot = boot_segment(rom)
    loader, calls = find_loader(rom, boot)
    loads = sorted({(a0, a0 + a2, a1) for _, t, a0, a1, a2, _t in calls
                    if t == loader and is_load_call(a0, a1, a2, len(rom))})
    boot_rom_end = boot["rom"] + boot["size"]
    game = [l for l in loads if l[0] == boot_rom_end]
    if len(game) != 1:
        raise ValueError("game segment not found")
    g = game[0]
    game = dict(name="game", rom=g[0], vram=g[2], size=g[1] - g[0])
    segs = [boot, game]
    for i, (s, e, v) in enumerate(table_overlays(rom, game, loader)):
        segs.append(dict(name="ovlA%02d" % i, rom=s, vram=v, size=e - s))
    overlays = [l for l in loads if l != g and l[2] >= 0x80200000]
    for i, (s, e, v) in enumerate(overlays):
        segs.append(dict(name="ovlB%02d" % i, rom=s, vram=v, size=e - s))
    # calls into boot and game (unique addresses) from every segment
    calls_in = set()
    for seg in segs:
        for off in range(0, seg["size"], 4):
            w = word(rom, seg["rom"] + off)
            if w >> 26 == 3:
                calls_in.add(((w & 0x3FFFFFF) << 2) | 0x80000000)
    for seg in segs:
        shared = seg["name"] not in ("boot", "game")
        seg["text"] = text_size(rom, seg["rom"], seg["vram"], seg["size"], () if shared else calls_in)
    return [s for s in segs if s["text"] > 0], loader


def main():
    rom = open(sys.argv[1], "rb").read()
    h = header(rom)
    segs, loader = segments(rom)
    print("game code %s rev %d, entry 0x%08X, loader 0x%08X" % (h["game_code"], h["revision"], h["entry"], loader))
    for s in segs:
        print("%-7s rom 0x%06X-0x%06X vram 0x%08X text 0x%05X (data from rom 0x%06X)"
              % (s["name"], s["rom"], s["rom"] + s["size"], s["vram"], s["text"], s["rom"] + s["text"]))


if __name__ == "__main__":
    main()
