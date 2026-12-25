"""Finds where one version's addresses are in another: code by lining up the
instructions, data by the addresses matching instructions load.

    python3 tools/match_versions.py <from.z64> <to.z64> [address or segment:address ...]

Prints each address given in the second ROM (an overlay's as
ovlB01:80330123), or a summary. Used to carry hooks and data addresses from
the USA version to the European one, whose code is nearly the same.
"""
import difflib
import os
import struct
import sys
from bisect import bisect_right
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from segments import segments


def words(rom, seg):
    return struct.unpack(">%dI" % (seg["text"] // 4), rom[seg["rom"]:seg["rom"] + (seg["text"] & ~3)])


def shape(w):
    """The instruction without its address parts."""
    op = w >> 26
    if op in (2, 3):  # j, jal
        return op << 26
    if op in (0x0F, 0x09, 0x0D) or op >= 0x20:  # lui, addiu, ori, loads and stores
        return w & 0xFFFF0000
    return w


def align(a, b):
    """Pairs of (start in a, start in b, length) of equal runs."""
    a, b = [shape(w) for w in a], [shape(w) for w in b]
    out, i, j = [], 0, 0
    WINDOW = 4096
    while i < len(a) and j < len(b):
        n = 0
        while i + n < len(a) and j + n < len(b) and a[i + n] == b[j + n]:
            n += 1
        if n:
            out.append((i, j, n))
            i, j = i + n, j + n
            continue
        # The nearest place where both go on the same for 24 instructions.
        near = defaultdict(list)
        K = 24
        for y in range(j, min(j + WINDOW, len(b) - K + 1)):
            near[tuple(b[y:y + K])].append(y)
        best = None
        for x in range(i, min(i + WINDOW, len(a) - K + 1)):
            for y in near.get(tuple(a[x:x + K]), ()):
                cost = (x - i) + (y - j)
                if best is None or cost < best[0]:
                    best = (cost, x, y)
            if best and x - i > best[0]:
                break
        x, y = (best[1], best[2]) if best else (len(a), len(b))
        # Inside the gap, a plain diff.
        for m in difflib.SequenceMatcher(None, a[i:x], b[j:y], autojunk=False).get_matching_blocks():
            if m.size:
                out.append((i + m.a, j + m.b, m.size))
        i, j = x, y
    return out


class Match:
    def __init__(self, rom_a, rom_b):
        sa, sb = segments(rom_a)[0], segments(rom_b)[0]
        assert [s["name"] for s in sa] == [s["name"] for s in sb], "the segments differ"
        self.code, self.votes, self.segs = {}, defaultdict(Counter), {}
        for s, t in zip(sa, sb):
            a, b = words(rom_a, s), words(rom_b, t)
            runs = align(a, b)
            self.code[s["name"]] = runs
            self.segs[s["name"]] = (s, t, a, b)
            self.data_refs(a, b, runs)
        self.addresses = sorted(self.votes)

    def data_refs(self, a, b, runs):
        """lui + low half pairs in matching code: the same variable in both."""
        for i, j, n in runs:
            ha, hb = {}, {}
            for k in range(n):
                w, v = a[i + k], b[j + k]
                op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
                if op == 0x0F:
                    ha[rt], hb[rt] = (w & 0xFFFF) << 16, (v & 0xFFFF) << 16
                elif (op in (0x09, 0x0D) or op >= 0x20) and rs in ha:
                    def low(x, h):
                        lo = x & 0xFFFF
                        return h + (lo - 0x10000 if op != 0x0D and lo & 0x8000 else lo)
                    x, y = low(w, ha[rs]), low(v, hb[rs])
                    if 0x80000000 <= x < 0x80800000:
                        self.votes[x][y] += 1
                    if op in (0x09, 0x0D) or op in (0x20, 0x21, 0x23, 0x24, 0x25):
                        if rt in ha:
                            del ha[rt], hb[rt]

    def find_code(self, name, addr):
        s, t = self.segs[name][:2]
        k = (addr - s["vram"]) // 4
        for i, j, n in self.code[name]:
            if i <= k < i + n:
                return t["vram"] + (j + k - i) * 4
        return None

    def find_data(self, addr):
        """(address, how sure): loaded by matching code, or between two such
        addresses that moved by the same amount."""
        if addr in self.votes:
            (y, n), = self.votes[addr].most_common(1)
            return y, "exact %d/%d" % (n, sum(self.votes[addr].values()))
        k = bisect_right(self.addresses, addr)
        if k == 0 or k == len(self.addresses):
            return None, "outside"
        lo, hi = self.addresses[k - 1], self.addresses[k]
        dl, dh = (self.votes[x].most_common(1)[0][0] - x for x in (lo, hi))
        note = "between +0x%X and -0x%X" % (addr - lo, hi - addr)
        return addr + dl, note + ("" if dl == dh else " MOVED DIFFERENTLY (%+d, %+d)" % (dl, dh))

    def find(self, addr, name=None):
        for n in [name] if name else ["boot", "game"]:
            s = self.segs[n][0]
            if s["vram"] <= addr < s["vram"] + s["text"]:
                r = self.find_code(n, addr)
                return r, "code" if r else "code CHANGED"
        return self.find_data(addr)


def main():
    m = Match(*(open(p, "rb").read() for p in sys.argv[1:3]))
    if len(sys.argv) > 3:
        for arg in sys.argv[3:]:
            name, _, addr = arg.rpartition(":")
            r, note = m.find(int(addr, 16), name or None)
            print(arg, "%08X" % r if r else "-", note)
        return
    for name, (s, t, a, b) in m.segs.items():
        same = sum(n for _, _, n in m.code[name])
        print("%-7s %6d / %6d instructions, %5d / %5d not matched" % (name, len(a), len(b), len(a) - same, len(b) - same))
    deltas = Counter()
    for x in m.addresses:
        deltas[m.votes[x].most_common(1)[0][0] - x] += 1
    print("data addresses:", len(m.addresses), "moved by:", deltas.most_common(12))


if __name__ == "__main__":
    main()
