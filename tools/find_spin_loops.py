#!/usr/bin/env python3
"""Lists the busy-wait loops in a Bomberman Hero ROM's code.

    python3 tools/find_spin_loops.py <rom.z64> [BMHSyms/bmh.<version>.syms.toml]

A busy-wait loop here is a short backward branch whose body calls nothing,
stores nothing and reads memory: the shape of a loop polling a flag another
thread or an interrupt sets. On the N64 an interrupt preempts such a loop; the
runtime only switches threads inside OS calls, so one of these spinning can
stall the game. Each one printed needs reading by hand: most are bounded
copies or searches, not waits. With the symbol file, each loop's function is
named.
"""
import re
import sys

from segments import segments, word

MAX_BODY = 12  # instructions


def is_branch(w):
    op = w >> 26
    if op in (0x04, 0x05, 0x06, 0x07, 0x14, 0x15, 0x16, 0x17):  # beq bne blez bgtz (+likely)
        return True
    if op == 0x01 and ((w >> 16) & 0x1F) in (0x00, 0x01, 0x02, 0x03):  # bltz bgez (+likely)
        return True
    if op == 0x11 and ((w >> 21) & 0x1F) == 0x08:  # bc1f / bc1t
        return True
    return False


def is_call(w):
    op = w >> 26
    return op == 0x03 or (op == 0 and (w & 0x3F) == 0x09)  # jal, jalr


def is_store(w):
    return (w >> 26) in (0x28, 0x29, 0x2B, 0x2A, 0x2E, 0x39, 0x3D, 0x3F)


def is_load(w):
    return (w >> 26) in (0x20, 0x21, 0x23, 0x24, 0x25, 0x31, 0x37, 0x22, 0x26)


def load_functions(path):
    funcs = []
    for m in re.finditer(r'name = "(\w+)", vram = 0x([0-9A-Fa-f]+), size = 0x([0-9A-Fa-f]+)', open(path).read()):
        funcs.append((int(m.group(2), 16), int(m.group(3), 16), m.group(1)))
    return funcs


def main():
    rom = open(sys.argv[1], "rb").read()
    funcs = load_functions(sys.argv[2]) if len(sys.argv) > 2 else []

    def func_name(vram):
        for start, size, name in funcs:
            if start <= vram < start + size:
                return name
        return "?"

    segs, _ = segments(rom)
    for seg in segs:
        for i in range(0, seg["text"], 4):
            w = word(rom, seg["rom"] + i)
            if not is_branch(w):
                continue
            off = w & 0xFFFF
            off = off - 0x10000 if off & 0x8000 else off
            if off >= 0 or -off > MAX_BODY:
                continue
            start = i + 4 + off * 4
            body = [word(rom, seg["rom"] + j) for j in range(start, i + 8, 4)]  # with the delay slot
            if any(is_call(b) or is_store(b) for b in body) or not any(is_load(b) for b in body):
                continue
            vram = seg["vram"] + i
            print("%s (ROM 0x%06X) 0x%08X  loop 0x%08X..0x%08X  %s" % (seg["name"], seg["rom"], vram, seg["vram"] + start, vram,
                                                         func_name(vram)))


if __name__ == "__main__":
    main()
