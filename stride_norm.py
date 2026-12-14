from __future__ import annotations

import argparse
import sys
from collections import defaultdict
from itertools import combinations
from pathlib import Path

import lz4.block

PAGE = 4096
OFFSETS = (1024, 2048, 3072)
REGION = 64
MIN_S, MAX_S = 2, 32
MIN_SCORE = 0.10

# Геометрия сэмпла фиксирована (страница всегда 4K) -> константы модуля.
POSITIONS = [off + i for off in OFFSETS for i in range(REGION - 3)]
MAX_D = POSITIONS[-1] - POSITIONS[0]
# TAB[D] = stride s, делящие D.
TAB = [[s for s in range(MIN_S, MAX_S + 1) if d % s == 0]
       for d in range(MAX_D + 1)]
# OPP[s] = число пар позиций сэмпла, у которых D % s == 0 (знаменатель).
OPP = [0] * (MAX_S + 1)
for _a, _b in combinations(POSITIONS, 2):
    for _s in TAB[abs(_b - _a)]:
        OPP[_s] += 1


def decide_stride(page: bytes) -> tuple[int, float]:
    """Повтор на расстоянии D поддерживает каждый s, делящий D.

    score[s] = votes[s] / OPP[s]; argmax выше порога, иначе 0.
    """
    groups: dict[int, list[int]] = defaultdict(list)
    for pos in POSITIONS:
        groups[int.from_bytes(page[pos:pos + 4], "little")].append(pos)

    votes = [0] * (MAX_S + 1)
    for group in groups.values():
        for a, b in combinations(group, 2):
            for s in TAB[abs(b - a)]:
                votes[s] += 1

    best, best_score = 0, 0.0
    for s in range(MIN_S, MAX_S + 1):
        if OPP[s] == 0:
            continue
        score = votes[s] / OPP[s]
        if score > best_score:
            best, best_score = s, score

    if best == 0 or best_score < MIN_SCORE:
        return 0, 0.0
    return best, best_score


def shuffle(page: bytes, stride: int) -> bytes:
    if stride <= 1:
        return page
    out = bytearray()
    for lane in range(stride):
        out += page[lane::stride]
    return bytes(out)


def unshuffle(data: bytes, stride: int, size: int) -> bytes:
    if stride <= 1:
        return data
    out = bytearray(size)
    pos = 0
    for lane in range(stride):
        n = len(range(lane, size, stride))
        out[lane::stride] = data[pos:pos + n]
        pos += n
    return bytes(out)


def compress(data: bytes) -> bytes:
    return lz4.block.compress(data, store_size=False)


def run_on_bytes(data: bytes) -> dict:
    """Полные страницы 4K решаются; неполный хвост сжимается как есть (stride 0)."""
    baseline_bytes = alg_bytes = 0
    pages = 0
    for i in range(0, len(data), PAGE):
        page = data[i:i + PAGE]
        pages += 1
        base = compress(page)
        baseline_bytes += len(base)
        stride, _ = decide_stride(page) if len(page) == PAGE else (0, 0.0)
        alg_bytes += len(base) if stride == 0 else len(compress(shuffle(page, stride)))
    inp = len(data)
    return {
        "pages": pages, "input": inp,
        "baseline": baseline_bytes, "algorithm": alg_bytes,
        "eff_baseline": 100.0 * (inp - baseline_bytes) / inp if inp else 0.0,
        "eff_algorithm": 100.0 * (inp - alg_bytes) / inp if inp else 0.0,
    }


def print_report(name: str, res: dict) -> None:
    print(f"\n{name}: страниц {res['pages']}")
    print(f"  несжатый:         {res['input']:>12} Б")
    print(f"  сжатый LZ4:       {res['baseline']:>12} Б  ({res['eff_baseline']:.2f}%)")
    print(f"  сжатый shuffle:   {res['algorithm']:>12} Б  ({res['eff_algorithm']:.2f}%)")


def main() -> None:
    global MIN_SCORE
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    ap = argparse.ArgumentParser(description="cross-only byte-shuffle + пер-расстоянная нормировка")
    ap.add_argument("files", nargs="+")
    ap.add_argument("--min-score", type=float, default=MIN_SCORE)
    args = ap.parse_args()
    MIN_SCORE = args.min_score
    tin = tb = ta = 0
    for f in args.files:
        res = run_on_bytes(Path(f).read_bytes())
        print_report(Path(f).name, res)
        tin += res["input"]; tb += res["baseline"]; ta += res["algorithm"]
    if len(args.files) > 1:
        print(f"\nИтого: несжатый {tin} Б; LZ4 {tb} Б; shuffle {ta} Б")


if __name__ == "__main__":
    main()
