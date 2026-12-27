"""Выбор шага для страницы 4 КиБ. По умолчанию меняется только оценка голосов.

Работа из каталога stride_lab:
    ../.venv/Scripts/python -B pair_votes/adaptive.py
    ../.venv/Scripts/python -B pair_votes/adaptive.py northwind 2115
"""
from collections import defaultdict
from itertools import combinations
from math import sqrt
from pathlib import Path
import sys
import csv

HERE = Path(__file__).resolve().parent
LAB = HERE.parent
DATA = LAB.parent / "data"
before = sys.dont_write_bytecode
sys.dont_write_bytecode = True
sys.path.insert(0, str(LAB))
try:
    from two_checks import stride_norm as old, stride, accept
finally:
    sys.path.pop(0)
    sys.dont_write_bytecode = before
STEPS = range(2, 33)
assert (old.OFFSETS, old.REGION, old.BITS, old.MIN_SCORE) == ((1024, 2048, 3072), 64, 1, .5)
N = old.OPP
INNER = [0, 0] + [3*sum(64-d for d in range(s, 64, s)) for s in STEPS]
PENALTY = [0., 0.] + [.5/sqrt(N[s]) for s in STEPS]
STRONG = [2*x for x in PENALTY]
MODES = ("original", "conf_lb", "split16", "weak_cross", "lb_agree", "lb_scale", "b_scale", "double_penalty")


def votes(page, split=False):
    """Каждая пара поддерживает все делители расстояния от 2 до 32."""
    groups = defaultdict(list)
    for i in old.POSITIONS:
        groups[page[i]].append(i)
    total, inside = [0]*33, [0]*33
    for positions in groups.values():
        for i,j in combinations(positions, 2):
            distance = j-i
            for s in old.TAB[distance]:
                total[s] += 1
            if split and distance < 64:
                for s in old.TAB[distance]:
                    inside[s] += 1
    return total, inside


def proposal(total, inner, page, mode):
    if mode == "original":
        best = max(STEPS, key=lambda s: total[s]/N[s])
        return best if total[best]/N[best] >= .5 else 0
    if mode == "split16":
        def score(s):
            return inner[s]/INNER[s] if s <= 16 else total[s]/N[s]
        best = max(STEPS, key=score)
        return best if score(best) >= .5 else 0

    # Основной вариант. При равенстве оценок остаётся меньший шаг.
    penalty = STRONG if mode=="double_penalty" else PENALTY
    best, high = 0, -1.
    for s in STEPS:
        score = total[s]/N[s] - penalty[s]
        if score > high:
            best, high = s, score
    if mode in ("conf_lb","double_penalty"):
        return best if high >= .5 else 0

    # Только сравнительные эксперименты, выключены по умолчанию.
    ok = high >= .5
    if not ok and best <= 16:
        iw = inner[best]/INNER[best]
        cross = (total[best]-inner[best])/(N[best]-INNER[best])
        adjusted = iw - .5/sqrt(INNER[best])
        if mode == "weak_cross":
            ok = cross <= 1/256 and adjusted >= .5
        elif mode == "lb_agree":
            ok = (max(STEPS, key=lambda s: inner[s]/INNER[s]) == best
                  and adjusted >= .5 and iw-cross >= .5)
        elif mode in ("lb_scale","b_scale"):
            ok = iw-cross >= .5*(1-1/best)
    if mode == "b_scale" and ok:
        count = sum(page[i:i+4] == page[i+best:i+best+4]
                    for pos in old.OFFSETS for i in range(pos, pos+61))
        ok = high > count/183
    return best if ok else 0


def choose_stride(page: bytes, mode="double_penalty") -> int:
    """k=1 по умолчанию. Возвращает шаг после обеих проверок либо 0."""
    if mode not in MODES:
        raise ValueError(mode)
    if len(page) != old.PAGE:
        return 0
    if mode == "original":
        s = old.decide_stride(page)[0]
    else:
        all_pairs, inside = votes(page, split=mode not in ("conf_lb","double_penalty"))
        s = proposal(all_pairs, inside, page, mode)
    if s and accept(stride.Probe(page, stride.sample(page)), s):
        return s
    return 0


def explain(name, index):
    with next(DATA.glob("*/"+name)).open("rb") as src:
        src.seek((index-1)*4096)
        page = src.read(4096)
    if len(page) != 4096:
        raise ValueError("Нужна полная страница, номер начинается с 1")
    total, inside = votes(page, True)
    probe = stride.Probe(page, stride.sample(page))
    import struct
    with (LAB/"cache"/(name+".u16")).open("rb") as f:
        f.seek((index-1)*66)
        sizes=struct.unpack("<33H",f.read(66))
    print("LZ4 before shuffle, bytes without common header:",sizes[0])
    print("stride total votes/possible  within    between    score    adjusted   stronger  checks  bytes_with_step")
    for s in sorted(STEPS,key=lambda s:-total[s]/N[s]):
        print(f"{s:2}  {total[s]:5}/{N[s]:5}  {inside[s]:4}/{INNER[s]:4}  "
              f"{total[s]-inside[s]:4}/{N[s]-INNER[s]:4}  "
              f"{total[s]/N[s]:8.5f}  {total[s]/N[s]-PENALTY[s]:8.5f}  {total[s]/N[s]-STRONG[s]:8.5f}  {accept(probe,s)}   {sizes[s]+1}")
    for mode in MODES:
        print(mode,choose_stride(page,mode))


def verify():
    paths = {p.name:p for p in DATA.glob("*/*") if p.is_file()}
    count = 0
    with (HERE/"decisions.csv").open() as f:
        for record in csv.DictReader(f):
            with paths[record["file"]].open("rb") as src:
                src.seek((int(record["page"])-1)*4096)
                page=src.read(4096)
            assert choose_stride(page) == int(record["double_penalty"])
            total, inner = votes(page,True)
            assert proposal(total,inner,page,"original")==old.decide_stride(page)[0]
            probe=stride.Probe(page,stride.sample(page))
            for mode in MODES:
                d=proposal(total,inner,page,mode)
                actual=d if d and accept(probe,d) else 0
                assert int(record[mode])==actual,(record,mode,actual)
                count+=1
    assert count == len(paths)*128*len(MODES)
    print("Verified",count,"decisions")

if __name__=="__main__":
    if len(sys.argv)==3:
        explain(sys.argv[1],int(sys.argv[2]))
    else:
        verify()
