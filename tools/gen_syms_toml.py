"""Build an N64Recomp symbol file for one version from spimdisasm's function scan.

    python3 tools/gen_syms_toml.py <rom.z64> <spim_dir> <n64sym.txt> <out.syms.toml>

The version (us, jp, ...) comes from the ROM header's game code; every
function name gets it as a prefix (us_func_80001234), so all versions'
recompiled code can be linked into one program. The exceptions are the SDK
functions N64Recomp replaces with the runtime's own or leaves out
(reimplemented_funcs and ignored_funcs in
lib/N64ModernRuntime/N64Recomp/src/symbol_lists.cpp): those keep their SDK
name, which is how N64Recomp recognizes them.

- One [[section]] per code segment (tools/segments.py), covering its text.
- Function starts and sizes come from spimdisasm (tools/run_spimdisasm.py).
- SDK names come from n64sym's signature scan. Names with _text_ are offsets
  inside a function and are skipped; a named start spimdisasm missed becomes
  a split point.
- Functions only reached through a pointer (built with lui/addiu, or a word
  in a segment's data) are often missed by spimdisasm; a function starts at
  such an address when it begins a stack frame and the code before it never
  falls through.
- N64Recomp can't branch into another function's interior, which
  hand-written code sharing tails does (libgcc, __osException). The target
  function is split there when possible, else the two are merged
  (fix_interior_branches).
- boot and game have their own addresses: us_func_XXXXXXXX. Overlays share
  addresses, so theirs carry their ROM offset: us_ovl_14C540_80330000.
- Hand corrections go in the OVERRIDES table below, so regenerating never
  loses them.
"""
import csv
import os
import struct
import sys

import rabbitizer

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from segments import header, segments

VERSIONS = {"NBDE": "us", "NBDJ": "jp", "NBDP": "eu"}

STATIC = ("boot", "game")

# version -> {(section name, vram) -> size, or None to drop the entry}. Filled
# in as functions are found mis-sized; see STATUS.md.
OVERRIDES = {"us": {}, "jp": {}, "eu": {}}

# Function starts spimdisasm missed, in every version: (section name, vram).
# The entry stub (BSS clear, stack) ends in `jr $t2` to 0x80000450, which
# spimdisasm took as part of the same function.
EXTRA_STARTS = [("boot", 0x80000450)]


# version -> {vram: name}: SDK functions n64sym's signatures missed, named
# from what they do (STATUS.md). N64Recomp's built-in lists replace or skip
# them by name.
#
# Each was told apart by what it calls and where it sits in the library:
# - osMotorStart: the twin of osMotorStop (n64sym finds that one), right after
#   it; the same code with the other motor command.
# - osDestroyThread, viMgrMain (the VI manager thread, started through a
#   pointer): they call the kernel's thread-queue routines.
# - __osSiGetAccess / __osPiGetAccess: the two identical access-queue takers,
#   each creating its queue (__osSiCreateAccessQueue / __osPiCreateAccessQueue)
#   on first use. __osSiRelAccess / __osPiRelAccess follow each, sending to
#   the same queue. (n64sym gives both pairs the SI names, so they're dropped.)
# - _MakeMotorData, __osPackRamReadData, __osPackRamWriteData: build the
#   controller pak commands (they CRC the pak address, __osContAddressCrc).
# - __osPfsGetNextPage: walks a pak file's inode (__osPfsRWInode).
# - __osLeoResume: the 64DD's thread resume, linked in unused.
# - osEepromLongRead: the twin of osEepromLongWrite (n64sym finds that one),
#   right after it, calling osEepromRead instead of osEepromWrite.
# - osViGetNextFramebuffer: the twin of osViGetCurrentFramebuffer (n64sym finds
#   that one), right after it; it reads __osViNext instead of __osViCurr. The
#   game's scheduler holds every graphics task while the two differ, so an
#   unnamed copy (reading the game's own VI data, which nothing updates) stalls
#   the game after its first frame.
EXTRA_NAMES = {
    "us": {
        0x8003A240: "osMotorStart",
        0x80045AA0: "osDestroyThread",
        0x80031C48: "viMgrMain",
        0x80042840: "__osSiGetAccess",
        0x8003B6E0: "__osPiGetAccess",
        0x8003A3E0: "_MakeMotorData",
        0x8004393C: "__osPackRamReadData",
        0x80044714: "__osPackRamWriteData",
        0x800392A0: "__osPfsGetNextPage",
        0x800459AC: "__osLeoResume",
        0x80039F60: "osEepromLongRead",
        0x8003B724: "__osPiRelAccess",
        0x80042884: "__osSiRelAccess",
        0x80032220: "osViGetNextFramebuffer",
    },
    "jp": {
        0x8003A090: "osMotorStart",
        0x80045950: "osDestroyThread",
        0x80031A98: "viMgrMain",
        0x800426F0: "__osSiGetAccess",
        0x8003B590: "__osPiGetAccess",
        0x8003A230: "_MakeMotorData",
        0x800437EC: "__osPackRamReadData",
        0x800445C4: "__osPackRamWriteData",
        0x800390F0: "__osPfsGetNextPage",
        0x8004585C: "__osLeoResume",
        0x80039DB0: "osEepromLongRead",
        0x8003B5D4: "__osPiRelAccess",
        0x80042734: "__osSiRelAccess",
        0x80032070: "osViGetNextFramebuffer",
    },
    "eu": {
        0x8003A250: "osMotorStart",
        0x80045AB0: "osDestroyThread",
        0x80031C58: "viMgrMain",
        0x80042850: "__osSiGetAccess",
        0x8003B6F0: "__osPiGetAccess",
        0x8003A3F0: "_MakeMotorData",
        0x8004394C: "__osPackRamReadData",
        0x80044724: "__osPackRamWriteData",
        0x800392B0: "__osPfsGetNextPage",
        0x800459BC: "__osLeoResume",
        0x80039F70: "osEepromLongRead",
        0x8003B734: "__osPiRelAccess",
        0x80042894: "__osSiRelAccess",
        0x80032230: "osViGetNextFramebuffer",
    },
}


def sdk_names_kept():
    """reimplemented_funcs and ignored_funcs from N64Recomp's own source."""
    import re
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "lib", "N64ModernRuntime", "N64Recomp",
                        "src", "symbol_lists.cpp")
    src = open(path).read()
    names = set()
    for table in ("reimplemented_funcs", "ignored_funcs"):
        i = src.index("N64Recomp::" + table)
        names.update(re.findall(r'"([^"]+)"', src[i:src.index("};", i)]))
    return names


def read_spim(path):
    funcs = {}
    with open(path) as f:
        for row in csv.DictReader(f):
            funcs[int(row["address"], 16)] = int(row["length"], 16)
    return funcs


# n64sym name families that can't be in this cartridge: iQue (osBb), 64DD
# (leo, Leo), MusyX and the n_al audio library (the game has the plain al
# one). Their matches are false ones on small functions.
NOT_IN_GAME = ("osBb", "__osBb", "leo", "Leo", "__osLeo", "osLeo", "Mus", "n_al")


def read_n64sym(path):
    """n64sym's names, without offsets inside functions (_text_), names of
    libraries the game doesn't have, and names matched at more than one
    address (false matches on tiny functions)."""
    found = {}
    for line in open(path):
        parts = line.split()
        if len(parts) != 2 or "_text_" in parts[1] or parts[1].startswith(NOT_IN_GAME):
            continue
        found.setdefault(parts[1], set()).add(int(parts[0], 16))
    names = {}
    for name, addrs in found.items():
        if len(addrs) == 1:
            names.setdefault(addrs.pop(), name)
    return names


def outside_branch_targets(rom, rom_start, vram, size):
    """Targets of branches/jumps in [vram, vram+size) that land outside it."""
    targets = []
    for off in range(0, size, 4):
        word = struct.unpack(">I", rom[rom_start + off:rom_start + off + 4])[0]
        instr = rabbitizer.Instruction(word, vram + off)
        if instr.isBranch() or instr.uniqueId == rabbitizer.InstrId.cpu_j:
            target = instr.getBranchVramGeneric() if instr.isBranch() else instr.getInstrIndexAsVram()
            if not (vram <= target < vram + size):
                targets.append(target)
    return targets


def jal_targets(rom, segs):
    targets = set()
    for seg in segs:
        for off in range(0, seg["text"], 4):
            word = struct.unpack(">I", rom[seg["rom"] + off:seg["rom"] + off + 4])[0]
            if word >> 26 == 3:  # jal
                targets.add(((seg["vram"] + off) & 0xF0000000) | ((word & 0x3FFFFFF) << 2))
    return targets


def word_at(rom, seg, vram):
    off = seg["rom"] + vram - seg["vram"]
    return struct.unpack(">I", rom[off:off + 4])[0]


def is_terminator(word):
    """Unconditional b / j / jr: execution never falls through past its delay slot."""
    op = word >> 26
    if op == 2:  # j
        return True
    if op == 4 and (word >> 16) & 0x3FF == 0:  # beq $zero, $zero (b)
        return True
    return op == 0 and word & 0x3F == 8  # jr


def branch_target(word, vram):
    instr = rabbitizer.Instruction(word, vram)
    if instr.isBranch():
        return instr.getBranchVramGeneric()
    if instr.uniqueId == rabbitizer.InstrId.cpu_j:
        return instr.getInstrIndexAsVram()
    return None


def self_contained_tail(rom, seg, target, limit):
    """Size of the code from target up to its first unconditional exit, if every
    branch in it stays inside it; else None. Such a tail can be compiled as its
    own (overlapping) function, and branches into it become tail calls."""
    vram = target
    while vram + 4 < limit:
        word = word_at(rom, seg, vram)
        t = branch_target(word, vram)
        if t is not None and not (target <= t < limit):
            return None
        if is_terminator(word):
            end = vram + 8
            for v in range(target, end, 4):
                t = branch_target(word_at(rom, seg, v), v)
                if t is not None and not (target <= t < end):
                    return None
            return end - target
        vram += 4
    return None


def pointer_targets(rom, seg, all_segs):
    """Code addresses this segment's code builds with lui + addiu/ori, or stores
    as words in its data. Returns (code_refs, data_runs): code_refs maps
    target -> segment name; data_runs is a list of runs of consecutive data
    words, each a list of (target, segment name). A target in boot or game
    (unique addresses) belongs to that segment, one in the overlay range to
    this segment itself."""
    static = [s for s in all_segs if s["name"] in STATIC]

    def owner(addr):
        for s in static:
            if s["vram"] <= addr < s["vram"] + s["text"]:
                return s["name"]
        if seg["name"] not in STATIC and seg["vram"] <= addr < seg["vram"] + seg["text"]:
            return seg["name"]
        return None

    code_refs = {}
    hi = {}
    for off in range(0, seg["text"], 4):
        word = struct.unpack(">I", rom[seg["rom"] + off:seg["rom"] + off + 4])[0]
        op, rs, rt, imm = word >> 26, (word >> 21) & 31, (word >> 16) & 31, word & 0xFFFF
        if op == 0x0F:  # lui
            hi[rt] = imm << 16
        elif op in (0x09, 0x0D) and rs in hi:  # addiu / ori
            addr = (hi[rs] + (imm - 0x10000 if op == 0x09 and imm & 0x8000 else imm)) & 0xFFFFFFFF
            if owner(addr):
                code_refs[addr] = owner(addr)
    data_runs = []
    run = []
    data_start = seg["rom"] + seg["text"]
    for off in range(0, (seg["size"] - seg["text"]) & ~3, 4):
        addr = struct.unpack(">I", rom[data_start + off:data_start + off + 4])[0]
        if addr & 3 == 0 and owner(addr):
            run.append((addr, owner(addr)))
        elif run:
            data_runs.append(run)
            run = []
    if run:
        data_runs.append(run)
    return code_refs, data_runs


def split_at_pointer_targets(rom, seg, funcs, targets):
    """Start a function at each pointer target inside another function where the
    code before it never falls through (an unconditional exit and its delay
    slot): functions only reached through a pointer, which spimdisasm missed."""
    for target in sorted(targets):
        if target in funcs:
            continue
        owners = [a for a in funcs if a < target < a + funcs[a]]
        if not owners:
            continue
        owner = owners[0]
        if target - 8 >= owner and is_terminator(word_at(rom, seg, target - 8)):
            funcs[target] = owner + funcs[owner] - target
            funcs[owner] = target - owner


def starts_stack_frame(rom, seg, vram):
    word = word_at(rom, seg, vram)
    return word >> 16 == 0x27BD and word & 0x8000  # addiu $sp, $sp, -N


def data_pointer_targets(rom, seg, runs):
    """The targets in this segment from data words that begin with a stack
    frame (addiu $sp, $sp, -N). Data also holds jump tables, whose case labels
    look like any other code address but never start a stack frame. (A leaf
    function reached only from data is missed this way: add it to OVERRIDES.)"""
    targets = set()
    for run in runs:
        for t, name in run:
            if name == seg["name"] and starts_stack_frame(rom, seg, t):
                targets.add(t)
    return targets


def fix_interior_branches(rom, seg, funcs, dropped, tails):
    """Make every branch land on a function start or inside its own function.

    A branch from one function into the interior of another (hand-written
    code sharing tails) is fixed by splitting the target function there when
    the code before it never falls through (N64Recomp then emits a tail
    call), by compiling a self-contained tail starting there as its own
    overlapping function (tails: addr -> size), and otherwise by merging the
    two. funcs: addr -> size. Starts that
    disappear into a merged function go to dropped (addr -> size)."""
    for allow_split in (True, False):
        changed = True
        while changed:
            changed = False
            addrs = sorted(funcs)
            for addr in addrs:
                size = funcs[addr]
                rom_start = seg["rom"] + addr - seg["vram"]
                for target in outside_branch_targets(rom, rom_start, addr, size):
                    if target in funcs or target in tails:
                        continue  # tail call to a function start: fine
                    owners = [a for a in addrs if a <= target < a + funcs[a]]
                    if not owners:
                        continue
                    owner = owners[0]
                    tail = self_contained_tail(rom, seg, target, owner + funcs[owner]) if allow_split else None
                    if tail:
                        tails[target] = tail
                    elif allow_split and target - 8 >= owner and is_terminator(word_at(rom, seg, target - 8)):
                        funcs[target] = owner + funcs[owner] - target
                        funcs[owner] = target - owner
                    elif not allow_split:
                        lo = min(addr, owner)
                        hi = max(addr + size, owner + funcs[owner])
                        for a in [a for a in addrs if lo <= a < hi and a != lo]:
                            dropped.setdefault(a, funcs[a])
                            del funcs[a]
                        funcs[lo] = hi - lo
                    else:
                        continue
                    changed = True
                    break
                if changed:
                    break
    return funcs


def main():
    rom_path, spim_dir, n64sym_path, out_path = sys.argv[1:5]
    rom = open(rom_path, "rb").read()
    version = VERSIONS[header(rom)["game_code"]]
    all_segs = segments(rom)[0]
    all_jal_targets = jal_targets(rom, all_segs)
    code_ptr_targets = {}
    data_runs = []
    for seg in all_segs:
        code_refs, runs = pointer_targets(rom, seg, all_segs)
        for addr, name in code_refs.items():
            code_ptr_targets.setdefault(name, set()).add(addr)
        data_runs += runs
    lib_names = read_n64sym(n64sym_path)
    lib_names.update(EXTRA_NAMES[version])
    kept = sdk_names_kept()

    def func_name(seg, addr, size):
        if seg["name"] in STATIC:
            name = lib_names.get(addr)
            # A name N64Recomp replaces or skips must be a real function start:
            # not one this script split off (size mismatch is checked by hand).
            if name in kept:
                return name
            return "%s_%s" % (version, name) if name else "%s_func_%08X" % (version, addr)
        return "%s_ovl_%06X_%08X" % (version, seg["rom"], addr)

    used_names = set()
    out = []
    out.append("# Bomberman Hero (%s) symbol table for N64Recomp.\n" % version.upper())
    out.append("# Generated by tools/gen_syms_toml.py -- edit that script (OVERRIDES), not this file.\n")
    total = 0
    for seg in all_segs:
        start, end = seg["vram"], seg["vram"] + seg["text"]
        funcs = read_spim(os.path.join(spim_dir, seg["name"] + ".csv"))
        if seg["name"] in STATIC:
            for addr, name in lib_names.items():
                # A named start spimdisasm missed: only where something calls it.
                if start <= addr < end and addr not in funcs and addr in all_jal_targets:
                    funcs[addr] = 0
        for name, addr in EXTRA_STARTS:
            if name == seg["name"] and addr not in funcs:
                funcs[addr] = 0
                prev = max(a for a in funcs if a < addr)
                funcs[prev] = addr - prev
        # libultra's exception handler, __osException up to send_mesg, is one
        # function: N64Recomp leaves it out by name (it never runs under the
        # runtime), but spimdisasm splits it into pieces that read cop0
        # registers N64Recomp can't recompile.
        by_name = {n: a for a, n in lib_names.items()}
        exc, after = by_name.get("__osException"), by_name.get("send_mesg")
        if exc is not None and after is not None and start <= exc < after <= end:
            for a in [a for a in funcs if exc <= a < after]:
                del funcs[a]
            funcs[exc] = after - exc
            prev = [a for a in funcs if a < exc]
            if prev:
                funcs[max(prev)] = min(funcs[max(prev)] or exc - max(prev), exc - max(prev))
        addrs = sorted(funcs)
        for i, addr in enumerate(addrs):
            nxt = addrs[i + 1] if i + 1 < len(addrs) else end
            funcs[addr] = min(funcs[addr] or nxt - addr, nxt - addr)
        for key, size in OVERRIDES[version].items():
            if key[0] == seg["name"]:
                if size is None:
                    funcs.pop(key[1], None)
                else:
                    funcs[key[1]] = size
        targets = {t for t in code_ptr_targets.get(seg["name"], set()) if starts_stack_frame(rom, seg, t)}
        targets |= data_pointer_targets(rom, seg, data_runs)
        split_at_pointer_targets(rom, seg, funcs, targets)
        dropped = {}
        tails = {}
        funcs = fix_interior_branches(rom, seg, funcs, dropped, tails)
        if exc is not None and after is not None and start <= exc < after <= end:
            # the handler branches within itself: undo any split made inside it
            for a in [a for a in funcs if exc < a < after]:
                del funcs[a]
            for a in [a for a in tails if exc < a < after]:
                del tails[a]
            for a in [a for a in dropped if exc < a < after]:
                del dropped[a]
            funcs[exc] = after - exc
        addrs = sorted(funcs)
        out.append("\n[[section]]\nname = \"%s_%s\"\nrom = 0x%06X\nvram = 0x%08X\nsize = 0x%X\n\nfunctions = [\n"
                   % (version, seg["name"], seg["rom"], seg["vram"], seg["text"]))

        def emit(addr, size, comment=""):
            nonlocal total
            name = func_name(seg, addr, size)
            if name in used_names:
                name = "%s_%08X" % (name, addr)
            used_names.add(name)
            out.append("    { name = \"%s\", vram = 0x%08X, size = 0x%X },%s\n" % (name, addr, size, comment))
            total += 1

        for addr in addrs:
            if funcs[addr] > 0:
                emit(addr, funcs[addr])
        for addr, size in sorted(tails.items()):
            emit(addr, size, " # shared tail, also inside the function before it")
        # Entry points inside a merged function that something calls directly
        # stay callable as their own (overlapping) function.
        for addr in sorted(dropped):
            if addr in all_jal_targets:
                owner = max(a for a in funcs if a < addr)
                emit(addr, owner + funcs[owner] - addr, " # inside a merged function")
        out.append("]\n")
    open(out_path, "w").write("".join(out))
    print("wrote %d functions to %s" % (total, out_path))


if __name__ == "__main__":
    main()
