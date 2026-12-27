"""Проверка длинного периода отдельно на внутренних и внешних парах."""
from collections import defaultdict, Counter
from pathlib import Path
import csv
import struct
from cases import HERE,read

def run():
    data={p.name:p for p in (HERE.parent.parent/'data').glob('*/*') if p.is_file()}
    rows=defaultdict(list)
    for r in read("long_pages.csv"):
        rows[r["file"]].append({k:int(v) for k,v in r.items() if k!="file"})
    with (HERE/"confirm.csv").open("w",newline="") as output:
        wr=csv.writer(output)
        wr.writerow("file,from64,rejected64_net,other_rejected,confirmed,won,lost,tied,net,cost,optimal".split(","))
        for state in read("long_period.csv"):
            name=state["file"]
            c=Counter()
            with data[name].open("rb") as f, (HERE.parent/"cache"/(name+".u16")).open("rb") as cache:
                for r in rows[name]:
                    d=r["period"]
                    f.seek(4096*(r["page"]-1))
                    p=f.read(4096)
                    cache.seek(66*(r["page"]-1))
                    sizes=struct.unpack("<33H",cache.read(66))
                    assert sizes[0]-sizes[r["stride"]]-1==r["net"]
                    # For D > 32 the only within-region distance divisible by D is D itself.
                    inside=sum(p[i]==p[i+d] for off in (1024,2048,3072) for i in range(off,off+64-d))
                    ni=3*(64-d)
                    outside=r["period_votes"]-inside
                    no=r["period_N"]-ni
                    assert 0<=inside<=ni and 0<=outside<=no and no>0
                    g=r["net"]
                    if ni==0:
                        c["from64"]+=1
                        c["rejected64_net"]+=g
                    elif 2*inside<ni or 2*outside<no:
                        c["other_rejected"]+=1
                    else:
                        c["confirmed"]+=1
                        c["won"]+=g>0
                        c["lost"]+=g<0
                        c["tied"]+=g==0
                        c["net"]+=g
                        c["cost"]+=max(0,-g)
                        c["optimal"]+=r["transformed"]==r["oracle_size"]
            assert c["from64"]+c["other_rejected"]+c["confirmed"]==int(state["added"])
            wr.writerow([name]+[c[k] for k in "from64 rejected64_net other_rejected confirmed won lost tied net cost optimal".split()])

if __name__=="__main__":
    run()
