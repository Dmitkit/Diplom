#include "../pair_votes/pairs.hpp"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <array>
namespace fs=std::filesystem;
using Row=std::array<uint16_t,33>;
namespace experiment {
constexpr int LO=33,HI=64;
using Histogram=std::array<int,HI+1>;
struct Geometry {
    Histogram possible{};
    std::array<std::array<int,2>,HI+1> first{};
    Geometry() {
        for(int d=LO;d<=HI;++d){
            for(int i=0;i<192;++i)for(int j=0;j<i;++j){
                int dist=(i/64-j/64)*1024+i%64-j%64;
                possible[d]+=(dist%d==0);
            }
            for(int k=1;k<=2;++k)first[d][k-1]=((1024*k-63+d-1)/d)*d;
        }
    }
};
const Geometry geometry;
// Count the same pairs as in the original vote. A distance may vote for several D.
inline Histogram count_larger(const char* x){
    int h[2112];
    x+=1024;auto y=x+1024,z=y+1024;
    for(int delta=-63;delta<=63;delta++){
        int l=std::max(0,-delta),r=std::max(0,delta),n=64-std::abs(delta);
        h[1024+delta]=pv::diagonal(x+l,y+r,n)+pv::diagonal(y+l,z+r,n);
        h[2048+delta]=pv::diagonal(x+l,z+r,n);
    }
    Histogram v{};
    for(int d=LO;d<=HI;d++){
        if(d<64)v[d]=pv::diagonal(x,x+d,64-d)+pv::diagonal(y,y+d,64-d)+pv::diagonal(z,z+d,64-d);
        for(int k=1;k<=2;k++)
            for(int j=geometry.first[d][k-1];j<1024*k+64;j+=d)v[d]+=h[j];
    }
    return v;
}

struct Choice {int period=0,step=0,votes=0;bool passes=false;};
Choice extend(const char *p,const pv::Counts& c){
    auto v=count_larger(p);
    pv::Best b;
    for(int d=LO;d<=HI;++d)b.add(d,double(v[d])/geometry.possible[d]);
    int d=b.d;
    pv::Best sub;
    for(int s=2;s<=32;++s)if(d%s==0)sub.add(s,double(c.a[s])/pv::den.a[s]);
    return {d,sub.d,v[d],b.value>=.5&&sub.d&&pv::accept(p,d)};
}
}
int main(int argc,char** argv){
    using namespace experiment;
    static_assert(3904+31+2*HI<4096);
    std::ofstream out("oracle_gap/long_period.csv"),pages("oracle_gap/long_pages.csv");
    out<<"file,pages,prior,oracle,rejected,passed_score,composite,added,won,lost,tied,net,loss_bytes,optimal,remaining_gap\n";
    pages<<"file,page,period,stride,period_votes,period_N,stride_votes,stride_N,H,R,E,base,transformed,net,oracle_stride,oracle_size\n";
    for(int k=1;k<argc;++k){
        fs::path file=argv[k];auto name=file.filename().string();
        std::ifstream in(file,std::ios::binary), truth(fs::path("cache")/(name+".u16"),std::ios::binary);
        if(!in||!truth)throw std::runtime_error("input");
        char p[PAGE];Row r;long long n=0,base=0,opt=0,rejected=0,passed=0,composite=0,added=0,won=0,lost=0,net=0,cost=0,optimal=0;
        while(in.read(p,PAGE),in.gcount()){
            ++n;
            if(!truth.read((char*)r.data(),sizeof(Row)))throw std::runtime_error("oracle");
            auto size=[&](int i){return int(r[i])+(i!=0);};
            int best=0;
            for(int t=2;t<=32;++t) if(size(t)<size(best))best=t;
            opt+=size(0)-size(best);
            if(in.gcount()!=PAGE)continue;
            const auto c=pv::count<true>(p);
            pv::Best initial;
            for(int s=2;s<=32;++s)initial.add(s,double(c.a[s])/pv::den.a[s]);
            int old=initial.pass();
            if(old!=r[1])throw std::runtime_error("old");
            if(old && pv::accept(p,old)){base+=size(0)-size(old);continue;}
            ++rejected;
            const auto a=extend(p,c);
            int d=a.period,s=a.step;
            if(2*a.votes>=geometry.possible[d]){++passed;composite+=s!=0;}
            if(!a.passes)continue;
            char tmp[PAGE],block[CAP],raw[PAGE],outbuf[PAGE];
            shuffle(p,tmp,PAGE,s);
            int len=LZ4_compress_fast(tmp,block,PAGE,CAP,1);
            if(len!=r[s]||LZ4_decompress_safe(block,outbuf,len,PAGE)!=PAGE)throw std::runtime_error("size");
            unshuffle(outbuf,raw,PAGE,s);
            if(std::memcmp(raw,p,PAGE))throw std::runtime_error("restore");
            ++added;
            int delta=size(0)-size(s);
            net+=delta;cost+=std::max(-delta,0);won+=delta>0;lost+=delta<0;optimal+=size(s)==size(best);
            stride::Sample q(p);auto ev=q.evidence(d);
            pages<<name<<','<<n<<','<<d<<','<<s<<','<<a.votes<<','<<geometry.possible[d]<<','<<c.a[s]<<','<<pv::den.a[s]
                <<','<<q.hits(d)<<','<<ev.runs<<','<<ev.edges<<','<<size(0)<<','<<size(s)<<','<<delta<<','<<best<<','<<size(best)<<'\n';
        }
        if(!in.eof()||truth.peek()!=EOF)throw std::runtime_error("length");
        out<<name<<','<<n<<','<<base<<','<<opt<<','<<rejected<<','<<passed<<','<<composite<<','<<added<<','<<won<<','<<lost
           <<','<<added-won-lost<<','<<net<<','<<cost<<','<<optimal<<','<<opt-base-net<<'\n';
        out.flush();pages.flush();std::cout<<name<<std::endl;
    }
}
