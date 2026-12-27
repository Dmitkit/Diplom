"""Полный повтор всех экспериментов. Запуск из venv проекта с ключом -B."""
import os
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
LAB = HERE.parent
env = dict(os.environ, TMP=str(HERE), TEMP=str(HERE), TMPDIR=str(HERE), OMP_NUM_THREADS="1")
files = sorted((p for p in (LAB.parent/"data").glob("*/*") if p.is_file()),
               key=lambda p:p.stat().st_size)


def run(*args):
    subprocess.run(args,cwd=LAB,env=env,check=True)


def native(name):
    exe=HERE/(name+".exe")
    run("g++","-std=c++17","-O3","-march=native","-Wall","-Wextra",HERE/(name+".cpp"),
        "-o",exe,"-llz4")
    run(exe,*files)


if __name__=="__main__":
    native("compare")
    native("check")
    run(sys.executable,"-B",HERE/"adaptive.py")
    native("bench")
    run(sys.executable,"-B",HERE/"bench_python.py")
    run(sys.executable,"-B",HERE/"summary.py")
