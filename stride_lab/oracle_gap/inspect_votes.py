"""Пересчёт по реальным байтам. Выбор кандидата не использует сведения Oracle."""
import csv
from collections import Counter
from itertools import combinations
from pathlib import Path
import struct
import sys
from cases import HERE,read

LAB=HERE.parent
sys.path.insert(0,str(LAB))
try:
    import two_checks as tc
    from two_checks import stride_norm as old,stride
finally:
    sys.path.pop(0)
DATA={f.name:f for f in (LAB.parent/'data').glob('*/*') if f.is_file()}
pairs={s:[] for s in range(2,33)}
for i,j in combinations(old.POSITIONS,2):
    for s in old.TAB[j-i]:pairs[s].append((i,j))
assert all(len(pairs[s])==old.OPP[s] for s in pairs)

def raw(name,num):
    with DATA[name].open('rb') as src:
        src.seek(4096*(num-1))
        return src.read(4096)

def examine(name,num):
    page=raw(name,num)
    with (LAB/'cache'/(name+'.u16')).open('rb') as f:
        f.seek((num-1)*66)
        sizes=struct.unpack('<33H',f.read(66))
    size={s:sizes[s]+int(s>0) for s in [0,*pairs]}
    best=min(size.values())
    oracle=[s for s in size if size[s]==best]
    full=len(page)==4096
    probe=stride.Probe(page,stride.sample(page)) if full else None
    d=tc.choose_stride(page,"divisors")
    a=old.decide_stride(page)[0] if full else 0
    assert a==sizes[1]
    result=[]
    for s in pairs:
        row=dict(file=name,page=num,s=s,lz4=size[0],size=size[s],oracle=int(s in oracle),
                 applied=d,choices="|".join(map(str,oracle)),n=len(page))
        if full:
            w=[0,0,0]
            other=0
            for i,j in pairs[s]:
                if page[i]!=page[j]: continue
                if j-i<64:w[i//1024-1]+=1
                else:other+=1
            count=sum(64-x for x in range(s,64,s))
            N=len(pairs[s])
            H=probe.hits(s)
            R,E,_=probe.evidence(s)
            votes=sum(w)+other
            # Средняя доля совпадений по всему блоку на фиксированном расстоянии.
            def rate(t):
                return sum(x==y for x,y in zip(page,page[t:]))/(len(page)-t)
            pos=[i for off in stride.OFFSETS for i in range(off,off+32)]
            rr=[i for i in pos if page[i-s]==page[i]==page[i+s]==page[i+2*s]]
            ee=[i for i in rr if not page[i-1]==page[i]==page[i+1]]
            assert len(rr)==R and len(ee)==E
            row.update(votes=votes,N=N,score=votes/N,w1=w[0],w2=w[1],w3=w[2],per_region=count,
                       within=sum(w)/(3*count),cross=other,cross_n=N-3*count,between=other/(N-3*count),
                       H=H,R=R,E=E,checks=int(tc.accept(probe,s)),
                       lag1=rate(s),lag2=rate(2*s),lag3=rate(3*s),lag4=rate(4*s))
        result.append(row)
    if full:
        winner=max(result,key=lambda r:r["score"])
        assert (winner["s"] if winner["score"]>=.5 else 0)==a
        assert d==(a if winner["checks"] else 0)
    return result

def run():
    data=[]
    for line in (HERE/"selected.tsv").read_text().splitlines():
        name,index,kind=line.split()
        recs=examine(name,int(index))
        for r in recs:r["kind"]=kind
        data+=recs
    with (HERE/"votes.csv").open("w",newline="",encoding="utf-8") as out:
        wr=csv.DictWriter(out,fieldnames=list(data[0]))
        wr.writeheader()
        wr.writerows(data)
    print("Validated",len(data)//31,"pages,",len(data),"stride rows")

if __name__=="__main__":
    if len(sys.argv)==3:
        for record in examine(sys.argv[1],int(sys.argv[2])):print(record)
    else:run()
