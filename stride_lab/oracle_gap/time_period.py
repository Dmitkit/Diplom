"""Single-thread timings for the original and extended Python selectors."""
from period_choice import choices,tc,stride,DATA
from cases import HERE
from statistics import median
import csv
import time
import struct
import lz4.block


def packet(p,variant):
    s=choices(p)[3] if variant else tc.choose_stride(p,"divisors")
    out=lz4.block.compress(stride.shuffle(p,s),mode="fast",acceleration=1,store_size=False)
    return struct.pack("<H",len(out)|(32768 if s else 0))+(bytes([s]) if s else b"")+out


def run():
    with (HERE/"period_speed.csv").open("w",newline="") as out:
        wr=csv.writer(out)
        wr.writerow("file,method,pages,MiB_s,ns1,ns2,ns3,ns4".split(","))
        for k,name in enumerate(sorted(DATA)):
            p=DATA[name]
            full=p.stat().st_size//4096
            assert full>=128
            pages=[]
            with p.open("rb") as f:
                for i in range(128):
                    f.seek((2*i+1)*full//256*4096)
                    pages.append(f.read(4096))
            for m in (0,1):
                for block in pages[:4]:
                    assert stride.decode_page(packet(block,m))==block
            times=[[],[]]
            for j in range(4):
                for i in range(2):
                    m=(i+j+k)%2
                    t=time.perf_counter_ns()
                    n=sum(len(packet(block,m)) for block in pages)
                    times[m].append(time.perf_counter_ns()-t)
                    assert n>0
            for m in (0,1):
                speed=len(pages)*4096*1e9/2**20/median(times[m])
                wr.writerow([name,["original","confirmed"][m],len(pages),round(speed,4),*times[m]])
            print(name,flush=True)

if __name__=="__main__":
    run()
