"""Find function boundaries in every code segment with spimdisasm.

    python3 tools/run_spimdisasm.py <rom.z64> <out_dir>

Writes <out_dir>/<segment>.csv (spimdisasm --function-info) per segment;
tools/gen_syms_toml.py turns them into the N64Recomp symbol file. Segments
whose .csv already exists are skipped.
"""
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from segments import segments


def main():
    rom_path, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    rom = open(rom_path, "rb").read()

    def scan(s, asm):
        csv = os.path.join(out, s["name"] + ".csv")
        if os.path.exists(csv):
            return
        print(s["name"], hex(s["rom"]), hex(s["vram"]), hex(s["text"]), flush=True)
        subprocess.run([sys.executable, "-m", "spimdisasm.singleFileDisasm", rom_path, os.path.join(asm, s["name"]),
                        "--start", hex(s["rom"]), "--end", hex(s["rom"] + s["text"]), "--vram", hex(s["vram"]),
                        "--function-info", csv, "--compiler", "IDO", "--no-write-binary"],
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

    # spimdisasm also writes the disassembly, which is the game's code: kept out of the repo.
    with tempfile.TemporaryDirectory() as asm, ThreadPoolExecutor(os.cpu_count()) as pool:
        list(pool.map(lambda s: scan(s, asm), segments(rom)[0]))


if __name__ == "__main__":
    main()
