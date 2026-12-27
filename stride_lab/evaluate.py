"""Full corpus quality from oracle.cpp and bench verify, with Python cross-check."""
import argparse
import csv
import ctypes as C
from pathlib import Path
import re

import numpy as np
import lz4
import lz4.block
import stride

ROOT = Path(__file__).resolve().parent
DATA = sorted(p for p in (ROOT.parent / "data").glob("*/*") if p.is_file())
REPORTS = ROOT / "reports"
CACHE = ROOT / "cache"


def save(name, rows):
    REPORTS.mkdir(exist_ok=True)
    with (REPORTS / name).open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)


def historical():
    path = ROOT.parent / "results_bits1_t05.md"
    if not path.exists():
        return {}
    rows = {}
    for part in path.read_text(encoding="utf-8").split("## File: \u0060")[1:]:
        name = part.split("\u0060")[0].split("\\")[-1]
        rows[name] = tuple(map(int, re.findall(r"\| (\d+) \|", part)))
    return rows


def dll():
    select = C.CDLL(str(ROOT / "selector.dll")).select_pages
    select.argtypes = C.c_void_p, C.c_size_t, C.c_void_p, C.c_int
    select.restype = None
    return select


def tables():
    select = dll()
    old_report = historical()
    with (REPORTS / "verify.csv").open(encoding="utf-8") as f:
        check = {r["file"]: r for r in csv.DictReader(f)}
    for path in DATA:
        n = path.stat().st_size
        pages, tail = divmod(n, stride.PAGE)
        lengths = np.fromfile(CACHE / (path.name+".u16"), "<u2").reshape(-1, 33).astype("i4")
        assert len(lengths) == pages + bool(tail)
        old = lengths[:, 1].copy()
        lengths[:, 1] = base = lengths[:, 0]
        ids = np.arange(len(base))
        oracle = lengths.min(1)
        if path.name in old_report:
            assert (base.sum(), lengths[ids, old].sum(), oracle.sum()) == old_report[path.name], path
        pages_data = np.memmap(path, dtype="u1", mode="r", shape=(pages, stride.PAGE))
        names = {"old": old}
        for mode, name in enumerate(stride.MODES):
            decision = np.zeros(len(base), dtype="u1")
            select(pages_data.ctypes.data, pages, decision.ctypes.data, mode)
            names[name] = decision
        actual = check[path.name]
        assert int(actual["pages"]) == len(base)
        assert int(actual["transforms"]) == np.count_nonzero(names["full"])
        assert int(actual["bytes"]) == lengths[ids, names["full"]].sum(), path
        row = dict(file=path.name, input=n, pages=len(base), tail=tail,
                   base=base.sum(), oracle=oracle.sum(), tail_gain=int(base[-1]-oracle[-1]) if tail else 0)
        for key, s in names.items():
            size = lengths[ids, s]
            lost = size - base
            row[key] = size.sum()
            row[key+"_transforms"] = np.count_nonzero(s)
            row[key+"_bad"] = (lost > 0).sum()
            row[key+"_cost"] = lost.clip(min=0).sum()
            row[key+"_missed"] = (size-oracle)[s == 0].sum()
            row[key+"_wrong"] = (size-oracle)[s != 0].sum()
        yield path, row, names


def check_python(path, names):
    # Both Python methods use the identical lz4.block runtime.
    base = old = new = bad = cost = 0
    with path.open("rb") as f:
        for index, expected in enumerate(names["full"]):
            page = f.read(stride.PAGE)
            packet = stride.encode_page(page)
            s = packet[2] if packet[1] & 128 else 0
            if s != expected or stride.decode_page(packet) != page:
                raise RuntimeError(f"{path.name} page {index+1}, Python {s}, native {expected}")
            size = len(packet)-2-int(bool(s))
            ref = len(lz4.block.compress(page, store_size=False)) if s else size
            prev = int(names["old"][index])
            old += ref if not prev else len(lz4.block.compress(stride.shuffle(page, prev), store_size=False))
            base += ref
            new += size
            bad += size > ref
            cost += max(0, size-ref)
    return dict(file=path.name, version=lz4.library_version_string(), base=base, old=old,
                full=new, full_bad=bad, full_cost=cost, metadata=np.count_nonzero(names["full"]))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--python", action="store_true", help="also check every Python page and packet")
    args = parser.parse_args()
    native_rows, python_rows = [], []
    for path, row, names in tables():
        native_rows.append(row)
        if args.python:
            python_rows.append(check_python(path, names))
        print(path.name, row["base"]-row["full"], flush=True)
    save("quality.csv", native_rows)
    if args.python:
        save("python_quality.csv", python_rows)


if __name__ == "__main__":
    main()
