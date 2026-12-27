"""Reproduce the two controlled changes in decisions. No dataset-specific thresholds."""
from pathlib import Path
from collections import Counter
import csv
import subprocess
import sys
import argparse
from cases import HERE,read
import run as runner

def report():
    def integer(x):
        return f"{int(x):,}".replace(","," ").replace("-","−")
    baseline={r["file"]:r for r in read("summary.csv")}
    trials={(r["file"],r["method"]):r for r in read("retry.csv")}
    long={r["file"]:r for r in read("long_period.csv")}
    sep={r["file"]:r for r in read("confirm.csv")}
    times={(r["file"],r["method"]):float(r["MiB_s"]) for r in read("period_speed.csv")}
    assert len(baseline)==len(long)==len(sep)==31 and len(times)==62
    intro=(HERE/"hypotheses_intro.md").read_text(encoding="utf-8")
    main=[]
    prev=[]
    changes={r["file"]:[] for r in long.values()}
    for r in read("long_pages.csv"):
        changes[r["file"]].append(r)
    for f in baseline:
        a,b,c=baseline[f],long[f],sep[f]
        assert int(a["algorithm_saved"])==int(b["prior"]) and int(a["oracle_saved"])==int(b["oracle"])
        assert sum(int(x["net"]) for x in changes[f])==int(b["net"])
        assert sum(int(x["net"])<0 for x in changes[f])==int(b["lost"])
        assert int(c["confirmed"])==int(c["lost"])+int(c["won"])+int(c["tied"])
        gain=int(b["prior"])+int(c["net"])
        step=Counter((x["period"],x["stride"]) for x in changes[f]).most_common(1)
        mode="→".join(step[0][0]) if step else "—"
        speed=" / ".join(f"{times[f,m]:.2f}".replace(".",",") for m in ["original","confirmed"])
        main.append(f'| [{f}](files/{f}.md) | {mode} | {integer(b["net"])} | {integer(b["lost"])} | {integer(c["net"])} | '
                    f'{integer(c["lost"])} / {integer(c["confirmed"])} | {integer(gain)} | {integer(b["oracle"])} | {speed} |')
        def val(method):
            x=trials[f,method]
            return f'{integer(x["saved"])} ({x["bad"]}/{x["added"]})'
        prev.append(f'| {f} | {val("smallest_divisor")} | {val("best_divisor")} | {val("same_inside")} |')
    (HERE/"HYPOTHESES.md").write_text(intro.replace("@LONG@","\n".join(main)).replace("@RETRY@","\n".join(prev)),encoding="utf-8")
    print("Validated separate results for",len(main),"files")

if __name__=="__main__":
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--report-only",action="store_true")
    args=cli.parse_args()
    if not args.report_only:
        files=sorted(p for p in (runner.LAB.parent/"data").glob("*/*") if p.is_file())
        assert len(files)==31
        retry=runner.build(HERE/"retry.cpp")
        output=subprocess.check_output([retry,*files],cwd=runner.LAB,text=True)
        (HERE/"retry.csv").write_text(output,encoding="utf-8")
        runner.run(runner.build(HERE/"long_period.cpp"),*files)
        for f in ["confirm.py","period_choice.py","time_period.py"]:
            runner.run(sys.executable,"-B",HERE/f)
    report()
