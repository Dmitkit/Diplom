"""Median throughput, strict Pareto comparisons and gain in percentage points."""
from collections import defaultdict
import csv
from statistics import median
from evaluate import save, REPORTS


def summary(prefix):
    groups = defaultdict(list)
    with (REPORTS / (prefix+"times.csv")).open() as f:
        for r in csv.DictReader(f):
            groups[r["file"], r["method"], int(r["level"])].append(r)
    datasets = defaultdict(list)
    for (name, method, level), group in sorted(groups.items()):
        assert len(group) == (3 if prefix else 5)
        assert len({r["packet_bytes"] for r in group}) == 1
        size = int(group[0]["pages"]) * 4096
        speeds = [size * 1e9 / 2**20 / int(r["ns"]) for r in group]
        out = int(group[0]["packet_bytes"])
        datasets[name].append(dict(file=name, method=method, level=level,
                                   input=size, packet_bytes=out, efficiency=100*(1-out/size),
                                   speed=median(speeds), low=min(speeds), high=max(speeds)))
    rows = []
    for name, points in datasets.items():
        ref = [p for p in points if p["method"] in ("fast", "hc")]
        for p in points:
            # Positive margin means strictly better compression than ANY measured
            # plain LZ4 point at the same or higher median throughput.
            eligible = [q for q in ref if q["speed"] >= p["speed"]]
            p["margin_pp"] = (p["efficiency"]-max(q["efficiency"] for q in eligible)
                              if eligible else "")
            p["above_max_pp"] = p["efficiency"]-max(q["efficiency"] for q in ref)
            p["pareto"] = int(not any(q["speed"] >= p["speed"]
                                      and q["packet_bytes"] <= p["packet_bytes"]
                                      and (q["speed"] > p["speed"] or q["packet_bytes"] < p["packet_bytes"])
                                      for q in ref))
            rows.append({k: round(v, 6) if isinstance(v, float) else v for k, v in p.items()})
    save(prefix+"pareto.csv", rows)


if __name__ == "__main__":
    summary("")
    summary("python_")
