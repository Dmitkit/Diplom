"""Experimental fallback. The original decision and its checks always take priority."""
from collections import defaultdict
from itertools import combinations
from inspect_votes import old, stride, tc, DATA
from cases import read

LONG = range(33,65)
DISTANCES = max(old.POSITIONS)-min(old.POSITIONS)
TAB = [list(old.TAB[x])+[d for d in LONG if x%d==0] for x in range(DISTANCES+1)]
N = [0]*65
for i,j in combinations(old.POSITIONS,2):
    for d in TAB[j-i]:
        N[d]+=1
assert N[:33]==old.OPP
DIV = {d:[s for s in range(2,33) if d%s==0] for d in LONG}


def choices(page):
    """Return original choice, long period, fallback and separately confirmed fallback."""
    if len(page)!=4096:
        return 0,0,0,0
    groups=defaultdict(list)
    for i in old.POSITIONS:
        groups[page[i]].append(i)
    votes=[0]*65
    inside=[0]*65
    for indices in groups.values():
        for i,j in combinations(indices,2):
            distance=j-i
            for d in TAB[distance]:
                votes[d]+=1
            if 33<=distance<64:
                inside[distance]+=1
    score=lambda d:votes[d]/N[d]
    winner=max(range(2,33),key=score)
    q=stride.Probe(page,stride.sample(page))
    if score(winner)>=.5 and tc.accept(q,winner):
        return winner,0,winner,winner
    d=max(LONG,key=score)
    if score(d)<.5 or not DIV[d] or not tc.accept(q,d):
        return 0,d,0,0
    s=max(DIV[d],key=score)
    ni=3*(64-d)
    ok=ni>0 and 2*inside[d]>=ni and 2*(votes[d]-inside[d])>=N[d]-ni
    return 0,d,s,s if ok else 0


def choose_stride(page, *, confirm_regions=True):
    return choices(page)[3 if confirm_regions else 2]


def verify():
    events=defaultdict(dict)
    for r in read("long_pages.csv"):
        events[r["file"]][int(r["page"])]=(int(r["period"]),int(r["stride"]))
    selected=defaultdict(set)
    for r in read("votes.csv"): selected[r["file"]].add(int(r["page"]))
    total=0
    for t in read("confirm.csv"):
        file=t["file"]
        n=0
        with DATA[file].open("rb") as f:
            for index in sorted(set(events[file])|selected[file]):
                f.seek((index-1)*4096)
                p=f.read(4096)
                orig,d,s,both=choices(p)
                if index in selected[file]:
                    assert orig==tc.choose_stride(p,"divisors")
                if index in events[file]:
                    assert not orig and events[file][index]==(d,s),(file,index,d,s)
                    n+=bool(both)
                else:
                    assert s==both==orig
                total+=1
        assert n==int(t["confirmed"])
    print("Checked",total,"pages")

if __name__=="__main__":
    verify()
