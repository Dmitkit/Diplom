"""Run from the project venv. Writes only under stride_lab."""
from pathlib import Path
import argparse
import os
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
CACHE = ROOT / "cache"
REPORTS = ROOT / "reports"


def call(*args, csv=None):
    print(Path(args[0]).name, args[1] if len(args) > 1 else "", flush=True)
    env = dict(os.environ, TMP=str(CACHE), TEMP=str(CACHE), TMPDIR=str(CACHE),
               PYTHONDONTWRITEBYTECODE="1", OMP_NUM_THREADS="1",
               OPENBLAS_NUM_THREADS="1", MKL_NUM_THREADS="1", BLIS_NUM_THREADS="1",
               NUMEXPR_NUM_THREADS="1")
    result = subprocess.run(args, cwd=ROOT, check=True, env=env,
                            stdout=subprocess.PIPE if csv else None)
    if csv:
        (REPORTS / csv).write_bytes(result.stdout.replace(b"\r\n", b"\n"))


def build():
    for src, dst, flags in (
        ("oracle", "oracle.exe", ["-fopenmp"]),
        ("native", "selector.dll", ["-shared"]),
        ("codec", "codec.dll", ["-shared"]),
        ("alignment", "alignment.exe", []),
        ("bench", "bench.exe", []),
    ):
        call("g++", "-O3", "-march=native", "-std=c++17", "-Wall", "-Wextra",
             src+".cpp", "-o", dst, *flags, "-llz4")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-only", action="store_true")
    parser.add_argument("--reuse-oracle", action="store_true",
                        help="Use only if all datasets and LZ4 are unchanged")
    parser.add_argument("--oracle-threads", type=int, default=1,
                        help="Threads for offline Oracle sizes only (default: 1)")
    args = parser.parse_args()
    if args.oracle_threads < 1:
        parser.error("--oracle-threads must be positive")
    CACHE.mkdir(exist_ok=True)
    REPORTS.mkdir(exist_ok=True)
    files = sorted(p for p in (ROOT.parent / "data").glob("*/*") if p.is_file())
    build()
    if args.build_only:
        return
    call(sys.executable, "-B", "test_stride.py")
    if not args.reuse_oracle:
        call(ROOT/"oracle.exe", "--threads", str(args.oracle_threads), *files)
    call(ROOT/"bench.exe", "verify", *files, csv="verify.csv")
    call(ROOT/"alignment.exe", *files, csv="alignment.csv")
    call(sys.executable, "-B", "evaluate.py", "--python")
    call(ROOT/"bench.exe", "time", *files, csv="times.csv")
    call(sys.executable, "-B", "bench_python.py")
    call(sys.executable, "-B", "fast_codec.py", "--verify", *files, csv="batch.csv")
    for script in ("summarize", "figures", "page_view"):
        call(sys.executable, "-B", script+".py")


if __name__ == "__main__":
    main()
