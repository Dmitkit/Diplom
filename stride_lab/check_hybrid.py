"""Single-threaded comparison. Reuses raw LZ4 lengths only in the size report."""
import argparse
import csv
import random
import struct
import time
from pathlib import Path

import hybrid
import stride

ROOT = Path(__file__).resolve().parent
DATA = sorted(p for p in (ROOT.parent / "data").glob("*/*") if p.is_file())
REPORTS = ROOT / "reports"
ROW = struct.Struct("<33H")


def quality():
    with (REPORTS / "quality.csv").open() as f:
        expected = {r["file"]:r for r in csv.DictReader(f)}
    with (REPORTS / "hybrid.csv").open("w", newline="") as out:
        writer = csv.writer(out)
        writer.writerow("file,stage,pages,input,base,bytes,transforms,bad,cost,oracle".split(","))
        for path in DATA:
            totals = [[0]*4 for _ in hybrid.STAGES]
            base = oracle = n = 0
            with path.open("rb") as f, (ROOT/"cache"/(path.name+".u16")).open("rb") as cache:
                while p := f.read(stride.PAGE):
                    sz = ROW.unpack(cache.read(ROW.size))
                    n += 1
                    base += sz[0]
                    oracle += min(sz[0], min(sz[2:]))
                    choices = hybrid.all_stages(p, sz[1])
                    if n == 1 or n % 4096 == 0:
                        assert choices == tuple(hybrid.choose_stride(p, m) for m in hybrid.STAGES)
                        for m in hybrid.STAGES:
                            assert stride.decode_page(hybrid.encode_page(p, m)) == p
                    for a, d in zip(totals, choices):
                        delta = sz[d]-sz[0]
                        a[0] += sz[d]
                        a[1] += d != 0
                        a[2] += delta > 0
                        a[3] += max(delta, 0)
                assert cache.read(1) == b""
            ref = expected[path.name]
            assert [n, base, oracle, *totals[0]] == [int(ref[k]) for k in (
                "pages", "base", "oracle", "old", "old_transforms", "old_bad", "old_cost")]
            for stage, row in zip(hybrid.STAGES, totals):
                writer.writerow([path.name, stage, n, path.stat().st_size, base, *row, oracle])
            print(path.name, flush=True)


def timing():
    # Identical pages and packet headers for all candidates. Real old selection in the timer.
    order = random.Random(1897)
    methods = ["old", "windows", "full", "fast1"]
    def encode(p, mode):
        if mode == "fast1":
            block = hybrid.original.compress(p)
            return struct.pack("<H", len(block)) + block
        if mode == "full":
            return stride.encode_page(p)
        return hybrid.encode_page(p, mode)

    with (REPORTS / "hybrid_timing.csv").open("w", newline="") as out:
        writer = csv.writer(out)
        writer.writerow("file,method,rep,pages,packet_bytes,ns".split(","))
        for path in DATA:
            count = path.stat().st_size // stride.PAGE
            n = min(count, 64)
            pages = []
            with path.open("rb") as f:
                for i in range(n):
                    f.seek(((2*i+1)*count//(2*n))*stride.PAGE)
                    pages.append(f.read(stride.PAGE))
            for rep in range(-1, 3):
                order.shuffle(methods)
                for mode in methods:
                    blocks = pages[:3] if rep < 0 else pages
                    start = time.perf_counter_ns()
                    size = sum(len(encode(p, mode)) for p in blocks)
                    elapsed = time.perf_counter_ns()-start
                    if rep >= 0:
                        writer.writerow([path.name, mode, rep, n, size, elapsed])
            print("timed",path.name, flush=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--timing-only", action="store_true")
    args = ap.parse_args()
    if not args.timing_only:
        quality()
    timing()
