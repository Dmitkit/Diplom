"""Change one threshold at a time in a temporary build. No change to the codec."""
import csv
import os
import subprocess
import tempfile
from pathlib import Path

from evaluate import CACHE, DATA, REPORTS, ROOT, save

# (original expression, parametrized expression, default, alternatives)
TESTS = {
    "divisor_slack": ("h[j]>=peak-12", "h[j]>=peak-divisor_slack", 12, [-1, 0, 4, 8, 10, 11, 13, 16, 20, 24]),
    "min_windows": ("e.windows>=5", "e.windows>=min_windows", 5, [0, 3, 4, 6, 7, 8]),
    "window_runs": ("e.windows+=n>=3", "e.windows+=n>=window_runs", 3, [1, 2, 4, 6]),
    "min_peak": ("peak<32", "peak<min_peak", 32, [0, 24, 40, 48, 64]),
    "min_edges": ("e.edges>=54", "e.edges>=min_edges", 54, [0, 32, 48, 60, 72]),
    "run_percent": ("e.runs*4>=h[d]*3", "e.runs*100>=h[d]*run_percent", 75, [50, 65, 70, 80, 85, 90]),
    "max_text_adjacent": ("hits(1)>60", "hits(1)>max_text_adjacent", 60, [40, 80, 100, 256]),
}
DRIVER = r"""
#include <fstream>
#include <vector>
#include <array>
#include <iostream>
using Row=std::array<uint16_t,33>;
int main(int argc, char **argv){
    for(int f=1; f<argc; f+=2){
        std::ifstream in(argv[f], std::ios::binary), truth(argv[f+1],std::ios::binary);
        if(!in || !truth) return 1;
        std::vector<char> buf(2048*PAGE);
        std::vector<Row> sizes(2048);
        std::vector<std::array<long long,5>> totals(sizeof(configs)/sizeof(configs[0]));
        while(in.read(buf.data(),buf.size()), in.gcount()){
            const int n=int(in.gcount()), count=(n+PAGE-1)/PAGE;
            if(!truth.read(reinterpret_cast<char*>(sizes.data()),count*sizeof(Row)))return 2;
            for(size_t j=0;j<totals.size();j++){
                set_params(configs[j]);
                for(int i=0;i<count;i++){
                    int s=decide(buf.data()+i*PAGE,std::min(PAGE,n-i*PAGE));
                    const int bytes=sizes[i][s], loss=bytes-sizes[i][0];
                    auto &v=totals[j];
                    v[0]+=bytes; v[1]+=s!=0; v[2]+=loss>0;
                    v[3]+=std::max(loss,0); v[4]+=loss;
                }
            }
        }
        if(!in.eof() || truth.peek()!=EOF)return 3;
        for(auto &t:totals)std::cout<<t[0]<<" "<<t[1]<<" "<<t[2]<<" "<<t[3]<<" "<<t[4]<<"\n";
    }
}
"""


def main():
    source = (ROOT / "selector.hpp").read_text(encoding="utf-8").replace("#pragma once", "")
    default = {k: v[2] for k,v in TESTS.items()}
    cases = [("default", 0, default)]
    for key, (needle, repl, _, variants) in TESTS.items():
        assert source.count(needle) == 1, needle
        source = source.replace(needle, repl)
        for val in variants:
            cases.append((key, val, dict(default, **{key: val})))
    header = "static int " + ", ".join(default) + ";\n"
    header += "static const int configs[][" + str(len(default)) + "]={\n"
    header += ",\n".join("{" + ",".join(map(str, params.values())) + "}" for _,_,params in cases)
    header += "};\nvoid set_params(const int *x){"
    header += "".join(f"{key}=x[{j}];" for j, key in enumerate(default)) + "}\n"

    with tempfile.TemporaryDirectory(dir=CACHE) as tmp:
        exe = Path(tmp) / "probe.exe"
        subprocess.run(["g++", "-O3", "-march=native", "-std=c++17", "-I.", "-x", "c++",
                        "-", "-o", str(exe)], input=header+source+DRIVER, cwd=ROOT, text=True,
                       check=True, env=dict(os.environ, TMP=tmp, TEMP=tmp, TMPDIR=tmp))
        files = [str(x) for path in DATA for x in (path, CACHE / (path.name+".u16"))]
        result = subprocess.check_output([exe, *files], cwd=ROOT, text=True)
    lines = result.splitlines()
    assert len(lines) == len(DATA)*len(cases)
    with (REPORTS / "quality.csv").open() as f:
        baseline = {r["file"]:r for r in csv.DictReader(f)}
    rows = []
    for i, path in enumerate(DATA):
        for j, (key, val, _) in enumerate(cases):
            size, transformed, bad, cost, delta = map(int, lines[i*len(cases)+j].split())
            ref = baseline[path.name]
            if j == 0:
                assert [size, transformed, bad, cost] == [
                    int(ref[k]) for k in ("full","full_transforms","full_bad","full_cost")], path
            rows.append(dict(file=path.name, parameter=key, value=val, bytes=size,
                             transforms=transformed, bad=bad, cost=cost,
                             change_vs_default=size-int(ref["full"]),
                             change_vs_fast1=delta, net_vs_fast1=delta+transformed))
    save("thresholds.csv", rows)
    print(len(DATA), "files,", len(cases), "configurations")


if __name__ == "__main__":
    main()
