#include "page.hpp"
#include <algorithm>
#include <array>
#include <filesystem>
#include <charconv>
#include <string_view>
#include <omp.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace fs=std::filesystem;

#include "baseline.hpp"

using Row=std::array<uint16_t,33>; // slot 1 stores old decision, not a length
int main(int argc,char **argv){
    int start=1, threads=1;
    if(argc>=2 && std::string_view(argv[1])=="--threads"){
        if(argc<4) {std::cerr<<"Usage: oracle --threads N file...\n";return 1;}
        std::string_view count(argv[2]);
        auto value=std::from_chars(count.begin(),count.end(),threads);
        if(value.ec!=std::errc{} || value.ptr!=count.end() || threads<1){
            std::cerr<<"Expected a positive thread count\n";return 1;
        }
        start=3;
    }
    if(argc<=start) return 1;
    omp_set_dynamic(0);
    fs::create_directories("cache");
    const Votes old;
    std::cout<<"LZ4 "<<LZ4_versionString()<<"  Oracle threads requested: "<<threads<<std::endl;
    for(int k=start;k<argc;k++){
        fs::path file=argv[k];
        std::ifstream in(file,std::ios::binary);
        auto dst=fs::path("cache")/(file.filename().string()+".u16");
        std::ofstream out(dst,std::ios::binary);
        if(!out || !in) throw std::runtime_error("open failed");
        std::vector<char> buf(4096*PAGE);
        std::vector<Row> rows(4096);
        long long base=0,chosen=0,oracle=0;
        while(in.read(buf.data(),buf.size()), in.gcount()){
            const int size=int(in.gcount()), count=(size+PAGE-1)/PAGE;
            // Only independent candidate lengths, outside all speed tests.
            #pragma omp parallel for schedule(dynamic,32) num_threads(threads) if(threads>1)
            for(int i=0;i<count;i++){
                const char *p=buf.data()+i*PAGE;
                char tmp[PAGE], packed[CAP];
                int n=std::min(PAGE,size-i*PAGE);
                auto &r=rows[i];
                for(int s=0;s<=32;s++){
                    if(s==1) continue;
                    if(s) shuffle(p,tmp,n,s);
                    r[s]=LZ4_compress_default(s?tmp:p,packed,n,CAP);
                    if(!r[s]) std::abort();
                }
            }
            for(int i=0;i<count;i++){
                auto &r=rows[i];
                r[1]=size-i*PAGE>=PAGE?old.choose(buf.data()+i*PAGE):0;
                base+=r[0]; chosen+=r[r[1]];
                oracle+=std::min(r[0],*std::min_element(r.begin()+2,r.end()));
            }
            out.write(reinterpret_cast<const char*>(rows.data()),count*sizeof(Row));
            if(!out) throw std::runtime_error("write failed");
        }
        if(!in.eof()) throw std::runtime_error("read failed");
        out.close();
        std::cout<<file.filename()<<" "<<base<<" "<<chosen<<" "<<oracle<<std::endl;
    }
}
