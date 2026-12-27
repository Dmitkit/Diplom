#include "baseline.hpp"
#include "fast.hpp"
#include "selector.hpp" // sample positions and low-level vector comparisons only
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using Row = std::array<uint16_t,33>;
constexpr int CHUNK = 1024, REPEATS = 4;
const Votes votes;

int local_candidate(const stride::Sample& q) {
    int best = 2, high = q.hits(2);
    for (int d=3; d<=32; ++d) {
        const int h = q.hits(d);
        if (h > high) { best = d; high = h; }
    }
    return best;
}

// Both methods call this exact predicate. No support count or content-type branch.
bool accept(const stride::Sample& q, int d) {
    using namespace stride;
    int hits=0, runs=0, edges=0;
    for (int i=0; i<8; ++i) {
        const char* b = q.p + OFF[i];
        vec x = q.a[i], pair = eq(x,load(b+d));
        vec four = _mm256_and_si256(pair,_mm256_and_si256(eq(x,load(b-d)),eq(x,load(b+2*d))));
        vec flat = _mm256_and_si256(eq(x,load(b-1)),eq(x,load(b+1)));
        hits += count(pair);
        runs += count(four);
        edges += count(_mm256_andnot_si256(flat, four));
    }
    return 4*runs >= 3*hits && edges >= 54;
}

int select_stride(const char* p, int n, int method) {
    if (n != PAGE) return 0;
    if (method == 0) {
        const int d = votes.choose(p);
        return d && accept(stride::Sample(p),d) ? d : 0;
    }
    const stride::Sample q(p);
    const int d = local_candidate(q);
    return accept(q,d) ? d : 0;
}

int encode_pair(const char *p, int n, int method, char *out) {
    const int d = select_stride(p,n,method);
    alignas(64) char shuffled[PAGE];
    if (d) { fast_shuffle(p,shuffled,d); p=shuffled; out[2]=char(d); }
    int len = LZ4_compress_fast(p,out+2+(d!=0),n,CAP,1);
    if (!len) throw std::runtime_error("compress");
    out[0]=char(len);
    out[1]=char((len>>8)|(d?128:0));
    return len+2+(d!=0);
}

struct Result {
    long long payload=0, transformed=0, bad=0, cost=0, wins=0;
    std::array<long long,REPEATS> ns{};
    void check(const char *src,int n,const char *out,const Row& sizes) {
        int d=(out[1]&128)?byte_t(out[2]):0;
        int len=byte_t(out[0])+((out[1]&127)<<8);
        if (d>32 || d==1 || sizes[d]!=len) throw std::runtime_error("size vs cache");
        char tmp[PAGE],raw[PAGE];
        if (LZ4_decompress_safe(out+2+(d!=0),tmp,len,PAGE)!=n) throw std::runtime_error("decode");
        if (d) unshuffle(tmp,raw,n,d);
        if (std::memcmp(src,d?raw:tmp,n)!=0) throw std::runtime_error("round trip");
        payload+=len; transformed+=d!=0; bad+=len>sizes[0]; wins+=len<sizes[0];
        cost+=std::max(0,len-sizes[0]);
    }
};

int main(int argc,char** argv) {
    if (argc<2) return 1;
    std::cout<<"file,method,version,input,pages,base,oracle,payload,transforms,packet_bytes,bad,cost,wins,ns1,ns2,ns3,ns4\n";
    std::vector<char> input(CHUNK*PAGE),out(CHUNK*(CAP+3));
    std::vector<Row> cache(CHUNK);
    for (int k=1; k<argc; ++k) {
        const fs::path file=argv[k];
        const std::string name=file.filename().string();
        std::ifstream in(file,std::ios::binary);
        std::ifstream truth(fs::path("cache")/(name+".u16"),std::ios::binary);
        if (!in || !truth) throw std::runtime_error("input or oracle cache missing");
        long long base=0, oracle=0, bytes=0, pages=0;
        Result stats[2];
        int chunk=0;
        while (in.read(input.data(),input.size()), in.gcount()) {
            const int size=int(in.gcount()), count=(size+PAGE-1)/PAGE;
            if (!truth.read(reinterpret_cast<char*>(cache.data()),count*sizeof(Row)))
                throw std::runtime_error("short cache");
            for (int i=0;i<count;++i) {
                auto& row=cache[i];
                base+=row[0];
                oracle+=std::min(row[0],*std::min_element(row.begin()+2,row.end()));
            }
            bytes+=size; pages+=count;
            if (chunk==0) for(int m=0;m<2;++m)
                for(int i=0;i<std::min(32,count);++i)
                    encode_pair(input.data()+i*PAGE,std::min(PAGE,size-i*PAGE),m,out.data());
            int expected[2]={};
            for (int rep=0;rep<REPEATS;++rep) for (int pass=0;pass<2;++pass) {
                int m=(chunk+k+rep+pass)%2, amount=0;
                const auto t=Clock::now();
                for(int i=0;i<count;++i)
                    amount+=encode_pair(input.data()+i*PAGE,std::min(PAGE,size-i*PAGE),m,out.data()+amount);
                stats[m].ns[rep]+=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-t).count();
                if (rep==0) {
                    int pos=0;
                    for(int i=0;i<count;++i) {
                        auto p=out.data()+pos;
                        stats[m].check(input.data()+i*PAGE,std::min(PAGE,size-i*PAGE),p,cache[i]);
                        pos+=2+((p[1]&128)!=0)+byte_t(p[0])+((p[1]&127)<<8);
                    }
                    expected[m]=pos;
                }
                if (amount!=expected[m]) throw std::runtime_error("inconsistent packet sizes");
            }
            ++chunk;
        }
        if(!in.eof() || truth.peek()!=EOF) throw std::runtime_error("input/cache mismatch");
        for (int m=0;m<2;++m) {
            const auto& r=stats[m];
            std::cout<<name<<','<<(m?"local":"divisors")<<','<<LZ4_versionString()<<','<<bytes<<','<<pages
                     <<','<<base<<','<<oracle<<','<<r.payload<<','<<r.transformed<<','
                     <<r.payload+r.transformed+2*pages<<','<<r.bad<<','<<r.cost<<','<<r.wins;
            for (auto v:r.ns) std::cout<<','<<v;
            std::cout<<std::endl;
        }
    }
}
