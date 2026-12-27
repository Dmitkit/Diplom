"""Нумерация с единицы. Важность причины измеряется потерей в байтах."""
from collections import defaultdict
from pathlib import Path
import csv

HERE=Path(__file__).resolve().parent
def read(name):
    with (HERE/name).open(encoding="utf-8-sig",newline="") as src:
        yield from csv.DictReader(src)

def select():
    groups=defaultdict(list)
    for r in read("pages.csv"):
        if int(r["gap"])>0:
            groups[r["file"],r["stage"]].append((int(r["gap"]),int(r["page"])))
    stages=defaultdict(list)
    for r in read("stages.csv"):
        stages[r["file"]].append((int(r["oracle"])-int(r["actual"]),r["stage"]))
    extra={"mr":[29,1300],"northwind":[2115],"sao":[200],"x-ray":[71],
           "salaries":[9590],"datastore":[5000],"nci":[1512],"chinook":[180],"pitches":[571]}
    with (HERE/"selected.tsv").open("w") as out:
        for name,rows in stages.items():
            ordered=sorted(rows,key=lambda x:-x[0])
            selected={}
            if not ordered[0][0]:
                selected[1]="control"
            for rank,(cost,stage) in enumerate(ordered):
                if not cost:continue
                g=sorted(groups[name,stage])
                assert sum(x for x,_ in g)==cost
                selected[g[len(g)//2][1]]="primary" if not rank else "secondary"
            for page in extra.get(name,[]):
                selected.setdefault(page,"extra")
            for page,kind in selected.items():
                print(name,page,kind,file=out)

if __name__=="__main__":
    select()
