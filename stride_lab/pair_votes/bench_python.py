"""Три прохода в один поток. Сравнение на одинаковых 128 страницах каждого файла."""
from adaptive import DATA,HERE,choose_stride,stride
import lz4
import lz4.block
import csv
import time
import struct

METHODS = ("original","conf_lb","double_penalty")


def encode(page,mode):
    s=choose_stride(page,mode)
    data=lz4.block.compress(stride.shuffle(page,s),mode="fast",acceleration=1,store_size=False)
    return struct.pack("<H",len(data)|(32768 if s else 0))+(bytes([s]) if s else b"")+data


def main():
    with (HERE/"python_timing.csv").open("w",newline="") as output:
        out=csv.writer(output)
        out.writerow("file,method,bytes,packet_bytes,ns1,ns2,ns3,version".split(","))
        files=sorted((p for p in DATA.glob("*/*") if p.is_file()),key=lambda p:p.stat().st_size)
        for k,path in enumerate(files):
            full=path.stat().st_size//4096
            assert full>=128
            pages=[]
            with path.open("rb") as f:
                for i in range(128):
                    f.seek(((2*i+1)*full//256)*4096)
                    pages.append(f.read(4096))
            timed={m:[] for m in METHODS}
            sizes={}
            for m in METHODS:
                for p in pages[:4]:
                    assert stride.decode_page(encode(p,m))==p
            for j in range(3):
                for i in range(3):
                    m=METHODS[(i+j+k)%3]
                    t=time.perf_counter_ns()
                    n=sum(len(encode(p,m)) for p in pages)
                    timed[m].append(time.perf_counter_ns()-t)
                    assert sizes.setdefault(m,n)==n
            for m in METHODS:
                out.writerow([path.name,m,len(pages)*4096,sizes[m],*timed[m],lz4.library_version_string()])
            output.flush()
            print(path.name,flush=True)

if __name__=="__main__":
    main()
