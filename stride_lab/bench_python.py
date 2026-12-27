"""Independent timings using the Python wheel and the original Python selector."""
import csv
from pathlib import Path
import random
import struct
import sys
import time

import lz4
import lz4.block
import stride

ROOT = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
from vote_reference import baseline as old


def encode(page, method, level):
    if method == "new":
        return stride.encode_page(page, acceleration=level)
    if method == "old":
        s = old.decide_stride(page)[0]
        block = old.compress(old.shuffle(page, s))
        return struct.pack("<H", len(block) | (0x8000 if s else 0)) + (bytes([s]) if s else b"") + block
    if method == "hc":
        block = lz4.block.compress(page, mode="high_compression", compression=level, store_size=False)
    else:
        block = lz4.block.compress(page, mode="fast", acceleration=level, store_size=False)
    return struct.pack("<H", len(block)) + block


def main():
    methods = [("fast", k) for k in (1, 2, 4, 8, 16, 32, 64)]
    methods += [("hc", k) for k in (2, 3, 4, 6, 9, 12)] + [("new", 1), ("old", 1)]
    order = random.Random(3465)
    (ROOT / "reports").mkdir(exist_ok=True)
    with (ROOT / "reports/python_times.csv").open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow("file method level rep pages packet_bytes ns lz4".split())
        for path in sorted((ROOT.parent / "data").glob("*/*")):
            total = path.stat().st_size // stride.PAGE
            n = min(total, 128)
            pages = []
            with path.open("rb") as f:
                for i in range(n):
                    f.seek(((2*i + 1)*total//(2*n))*stride.PAGE)
                    pages.append(f.read(stride.PAGE))
            for rep in range(-1, 3):
                order.shuffle(methods)
                for method, level in methods:
                    sample = pages if rep >= 0 else pages[:3]
                    t = time.perf_counter_ns()
                    size = sum(len(encode(p, method, level)) for p in sample)
                    ns = time.perf_counter_ns() - t
                    if rep >= 0:
                        writer.writerow([path.name, method, level, rep, n, size, ns,
                                         lz4.library_version_string()])
            print(path.name, flush=True)


if __name__ == "__main__":
    main()
