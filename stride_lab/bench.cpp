#include "encoder.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <vector>

using Clock=std::chrono::steady_clock;
namespace fs=std::filesystem;
constexpr int MAX_SAMPLE=1024, REPEATS=5;
struct Method {std::string name; int level,mode;}; // -3 HC, -2 fast, -1 baseline selector

void verify(const fs::path& file){
    std::ifstream in(file,std::ios::binary);
    if(!in)throw std::runtime_error("open");
    char p[PAGE], packed[CAP+3], tmp[PAGE], raw[PAGE];
    uint64_t bytes=0,records=0,strides=0;
    while(in.read(p,PAGE),in.gcount()){
        int n=int(in.gcount());
        int packet=encode(p,n,packed,2,1,nullptr);
        int length=byte_t(packed[0])+((packed[1]&127)<<8);
        int s=(packed[1]&128)?byte_t(packed[2]):0;
        if(packet!=length+2+(s!=0) || (s && (s<2 || s>32)))throw std::runtime_error("header");
        int decoded=LZ4_decompress_safe(packed+2+(s!=0),tmp,length,PAGE);
        if(decoded!=n)throw std::runtime_error("length");
        if(s)unshuffle(tmp,raw,n,s);
        if(memcmp(s?raw:tmp,p,n))throw std::runtime_error("round trip");
        bytes+=length;records++;strides+=(s!=0);
    }
    if(!in.eof())throw std::runtime_error("read");
    std::cout<<file.filename().string()<<','<<records<<','<<strides<<','<<bytes<<std::endl;
}

int main(int argc,char **argv){
    if(argc<3) return 1;
    const std::string action=argv[1];
    if(action=="verify"){
        std::cout<<"file,pages,transforms,bytes\n";
        // Exercise all tile sizes and the scalar fallback, including uneven rows.
        char a[PAGE],b[PAGE],c[PAGE];
        std::mt19937 rng(713);
        for(auto &x:a)x=char(rng());
        for(int s=2;s<=32;s++){
            shuffle(a,b,PAGE,s);fast_shuffle(a,c,s);
            if(memcmp(b,c,PAGE))throw std::runtime_error("SIMD shuffle");
        }
        for(int fi=2;fi<argc;fi++)verify(argv[fi]);
        return 0;
    }
    if(action!="time")return 1;
    std::vector<Method> methods;
    for(int k:{1,2,4,8,16,32,64})methods.push_back({"fast",k,-2});
    for(int k:{2,3,4,6,9,12})methods.push_back({"hc",k,-3});
    for(int k:{1,2,4,8,16})methods.push_back({"new",k,2});
    methods.push_back({"old",1,-1});
    std::vector<char> state(LZ4_sizeofStateHC());
    std::mt19937 order(3465);
    std::cout<<"file,method,level,rep,pages,packet_bytes,ns,lz4\n";
    for(int fi=2;fi<argc;fi++){
        fs::path file=argv[fi];
        std::ifstream in(file,std::ios::binary);
        int total=int(fs::file_size(file)/PAGE), pages=std::min(total,MAX_SAMPLE);
        if(!in || !pages)throw std::runtime_error("need full page");
        std::vector<char> input(pages*PAGE),output(pages*(CAP+3));
        for(int i=0;i<pages;i++){
            int index=static_cast<int>((2LL*i+1)*total/(2*pages));
            in.seekg(1LL*index*PAGE);
            if(!in.read(input.data()+i*PAGE,PAGE))throw std::runtime_error("read");
        }
        for(int rep=-1;rep<REPEATS;rep++){
            std::shuffle(methods.begin(),methods.end(),order);
            for(const auto &m:methods){
                int amount=0;
                int count=rep<0?std::min(pages,64):pages;
                auto start=Clock::now();
                for(int i=0;i<count;i++)
                    amount+=encode(input.data()+i*PAGE,PAGE,output.data()+amount,m.mode,m.level,state.data());
                auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();
                if(rep>=0)
                    std::cout<<file.filename().string()<<','<<m.name<<','<<m.level<<','<<rep<<','<<pages<<','<<amount<<','<<ns<<','<<LZ4_versionString()<<'\n';
            }
        }
        std::cout.flush();
    }
}
