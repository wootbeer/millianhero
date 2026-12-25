#!/usr/bin/env python3
"""Writes the RAM image n64sym scans for libultra functions: the boot and
game segments (tools/segments.py) at their addresses in an 8 MB RDRAM.

    python3 tools/ram_image.py <rom.z64> <out.bin>
    n64sym <out.bin> -s -t > syms/n64sym_<version>.txt    # a few minutes

n64sym is github.com/shygoo/n64sym. tools/gen_syms_toml.py reads its output.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from segments import segments


def main():
    rom = open(sys.argv[1], "rb").read()
    ram = bytearray(0x800000)
    for s in segments(rom)[0]:
        if s["name"] in ("boot", "game"):
            o = s["vram"] - 0x80000000
            ram[o:o + s["size"]] = rom[s["rom"]:s["rom"] + s["size"]]
    open(sys.argv[2], "wb").write(ram)


if __name__ == "__main__":
    main()
