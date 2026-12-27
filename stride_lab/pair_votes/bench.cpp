#include "frozen.hpp"
#include "../fast.hpp"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <chrono>
#include <stdexcept>
#include <vector>

using namespace pv;
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
constexpr int CHUNK=1024, NTEST=3, TRIALS=3;
constexpr Rule tested[NTEST]={ORIGINAL,CONF,STRONG};

template<Rule R>
int encode(const char *in,int length,char *packed){
    char shuffled[PAGE];
    int written=0;
    for(int i=0;i<length;i+=PAGE){
        const char* p=in+i;
        int n=std::min(PAGE,length-i);
        int d=0;
        if(n==PAGE){
            d=proposal<R>(pv::count<true>(p),p);
            if(!accept(p,d))d=0;
        }
        auto q=packed+written;
        if(d){
            fast_shuffle(p,shuffled,d);
            p=shuffled;q[2]=char(d);
        }
        int len=LZ4_compress_fast(p,q+2+(d!=0),n,CAP,1);
        if(!len)throw std::runtime_error("compress");
        q[0]=char(len);q[1]=char((len>>8)|(d?128:0));
        written+=len+2+(d!=0);
    }
    return written;
}
int main(int argc,char** argv){
    using Fn=int(*)(const char*,int,char*);
    Fn fn[NTEST]={encode<ORIGINAL>,encode<CONF>,encode<STRONG>};
    std::ofstream out("pair_votes/timing.csv");
    out<<"file,method,bytes,packet_bytes,ns1,ns2,ns3,version\n";
    std::vector<char> input(CHUNK*PAGE),packed(CHUNK*(CAP+3));
    for(int k=1;k<argc;++k){
        fs::path file=argv[k];auto name=file.filename().string();
        std::ifstream in(file,std::ios::binary);
        if(!in)throw std::runtime_error("missing input");
        long long ns[NTEST][TRIALS]{},total=0,sizes[NTEST]{};
        int chunk=0;
        while(in.read(input.data(),input.size()),in.gcount()){
            int length=int(in.gcount());
            total+=length;
            if(chunk==0)for(auto f:fn)f(input.data(),std::min(length,32*PAGE),packed.data());
            int expected[NTEST]{};
            for(int j=0;j<TRIALS;++j)for(int r=0;r<NTEST;++r){
                int i=(k+chunk+j+r)%NTEST;
                auto start=Clock::now();
                int size=fn[i](input.data(),length,packed.data());
                ns[i][j]+=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();
                if(j==0){expected[i]=size;sizes[i]+=size;}
                if(expected[i]!=size)throw std::runtime_error("size changed");
            }
            ++chunk;
        }
        if(!in.eof()||uintmax_t(total)!=fs::file_size(file))throw std::runtime_error("input");
        for(int i=0;i<NTEST;++i)
            out<<name<<','<<label[tested[i]]<<','<<total<<','<<sizes[i]<<','<<ns[i][0]<<','<<ns[i][1]<<','<<ns[i][2]<<','<<LZ4_versionString()<<'\n';
        out.flush();std::cout<<name<<std::endl;
    }
}
