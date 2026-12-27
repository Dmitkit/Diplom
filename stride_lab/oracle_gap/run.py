"""Regenerate the per-file reports using a local copy of the input datasets."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

HERE=Path(__file__).resolve().parent
LAB=HERE.parent
CACHE=LAB/"cache"

def run(*args):
    env=dict(os.environ,TMP=str(CACHE),TEMP=str(CACHE),TMPDIR=str(CACHE),OMP_NUM_THREADS="1")
    subprocess.run(args,cwd=LAB,env=env,check=True)

def build(src, *flags):
    out=src.with_suffix(".exe")
    run("g++","-std=c++17","-O3","-march=native","-Wall","-Wextra",*flags,src,"-o",out,"-llz4")
    return out

if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--reuse-oracle",action="store_true")
    args=cli.parse_args()
    files=sorted((f for f in (LAB.parent/"data").glob("*/*") if f.is_file()),key=lambda f:f.stat().st_size)
    known={line.split("\t")[0] for line in (HERE/"notes.tsv").read_text(encoding="utf-8").splitlines()}
    if len(files)!=len(known) or {f.name for f in files}!=known:
        cli.error("Expected the 31 data/*/* files described in notes.tsv")
    CACHE.mkdir(exist_ok=True)
    if not args.reuse_oracle:
        run(build(LAB/"oracle.cpp","-fopenmp"),*files)
    for name in ("analyze","periods"):
        run(build(HERE/(name+".cpp")),*files)
    for module in ("cases.py","inspect_votes.py","report.py"):
        run(sys.executable,"-B",HERE/module)
