"""Надстройка над stride_norm.decide_stride с порогом исходного скрипта.

Варианты chains, background и windows могут только отменить решение.
Вариант divisors дополнительно пробует меньший делитель. В tables разрешена
замена решения для полностью текстовой выборки. Все режимы однопоточные.
"""
from pathlib import Path
import argparse
import struct
import sys
import lz4.block
import stride

ROOT = Path(__file__).resolve().parent
from vote_reference import baseline as original

STAGES = ("old", "chains", "background", "windows", "divisors", "tables")


def checks(probe, d):
    """Три накопительных условия для уже выбранного шага."""
    h = probe.hits(d)
    runs, edges, support = probe.evidence(d)
    chains = h > 0 and 4*runs >= 3*h
    background = chains and edges >= 54
    windows = background and support >= 5
    return (d if chains else 0, d if background else 0, d if windows else 0)


def smaller(probe, d):
    """Сравниваем только делители предложенного исходным алгоритмом шага."""
    target = probe.hits(d)-12
    return next((j for j in stride.DIVS[d] if probe.hits(j) >= target), d)


def choose_stride(page, stage="windows"):
    if stage not in STAGES:
        raise ValueError(stage)
    if len(page) != stride.PAGE:
        return 0
    d, _ = original.decide_stride(page)
    if stage == "old" or (not d and stage != "tables"):
        return d
    raw = stride.sample(page)
    probe = stride.Probe(page, raw)
    if stage == "tables" and raw.translate(stride.ASCII).count(1) == 256:
        return probe.text(raw)
    if not d:
        return 0
    if stage in ("divisors", "tables"):
        return checks(probe, smaller(probe, d))[2]
    return checks(probe, d)[STAGES.index(stage)-1]


def all_stages(page, d):
    """В исследовании d можно взять из ранее проверенной колонки старых решений."""
    if len(page) != stride.PAGE:
        return (0,)*len(STAGES)
    raw = stride.sample(page)
    probe = stride.Probe(page, raw)
    decisions = checks(probe, d) if d else (0, 0, 0)
    alt = smaller(probe, d) if d else 0
    revised = decisions[-1] if alt == d else checks(probe, alt)[2]
    table = probe.text(raw) if raw.translate(stride.ASCII).count(1) == 256 else revised
    return (d, *decisions, revised, table)


def encode_page(page, stage="windows"):
    if not 0 < len(page) <= stride.PAGE:
        raise ValueError("Нужна страница длиной 1…4096 байт")
    d = choose_stride(page, stage)
    block = lz4.block.compress(original.shuffle(page, d), store_size=False)
    return struct.pack("<H", len(block) | (0x8000 if d else 0)) + (bytes([d]) if d else b"") + block


def explain(page):
    """Печать чисел без пробного сжатия, кроме явно указанного сравнения размеров."""
    from collections import Counter
    from itertools import combinations
    if len(page) != stride.PAGE:
        raise ValueError("Для разбора нужна полная страница")
    counts = Counter(page[i] for i in original.POSITIONS)
    pairs = sum(n*(n-1)//2 for n in counts.values())
    votes = [0]*33
    for i, j in combinations(original.POSITIONS, 2):
        if page[i] == page[j]:
            for s in original.TAB[j-i]:
                votes[s] += 1
    best = max(range(2, 33), key=lambda s: votes[s]/original.OPP[s])
    d = original.decide_stride(page)[0]
    raw = stride.sample(page)
    probe = stride.Probe(page, raw)
    print(f"Равных пар {pairs}, прибавлений голосов {sum(votes)}")
    print(f"Пик старого правила s{best}, {votes[best]}/{original.OPP[best]} = "
          f"{votes[best]/original.OPP[best]:.4f}, выбран шаг {d}")
    print("Текстовых байтов", raw.translate(stride.ASCII).count(1), "из 256")
    steps = dict(zip(STAGES, all_stages(page, d)))
    steps["full"] = stride.choose_stride(page)
    print("Решения", steps)
    h = probe.histogram()
    candidates = {best, max(range(2, 33), key=h.__getitem__), *steps.values()} - {0}
    print("Шаг, H, R, E, W")
    for s in sorted(candidates):
        print(s, h[s], *probe.evidence(s))
    print("Размеры блоков в локальном Python LZ4, только для диагностики")
    for s in sorted(candidates | {0}):
        print(s, len(original.compress(original.shuffle(page, s))))


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("file", type=Path)
    ap.add_argument("page", type=int, help="Номер от единицы")
    args = ap.parse_args()
    if args.page <= 0:
        ap.error("Нумерация с 1")
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    with args.file.open("rb") as f:
        f.seek((args.page-1)*stride.PAGE)
        explain(f.read(stride.PAGE))
