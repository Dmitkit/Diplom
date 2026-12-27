#include "frozen.hpp"
#include "../fast.hpp"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <stdexcept>
using namespace pv;
namespace fs=std::filesystem;
struct Stat {
    long long saved=0,selected=0,bad=0,cost=0,added=0,added_bad=0,removed=0,changed=0;
    void add(int d,int old,int gain){
        saved+=gain;selected+=d!=0;bad+=gain<0;cost+=std::max(-gain,0);
        added+=d&&!old;added_bad+=gain<0&&!old;removed+=!d&&old;changed+=d&&old&&d!=old;
    }
};
int compress_checked(const char* p,int n,int s){
    char tmp[PAGE],dec[PAGE],buf[CAP],raw[PAGE];
    if(s)fast_shuffle(p,tmp,s);
    int len=LZ4_compress_fast(s?tmp:p,buf,n,CAP,1);
    if(!len || LZ4_decompress_safe(buf,dec,len,PAGE)!=n) throw std::runtime_error("LZ4");
    if(s)unshuffle(dec,raw,n,s);
    if(std::memcmp(p,s?raw:dec,n))throw std::runtime_error("decode");
    return len;
}
int main(int argc,char** argv){
    std::ofstream out("pair_votes/check.csv");
    std::ofstream sample("pair_votes/decisions.csv");
    out<<"file,method,offset,bytes,pages,base,saved,selected,bad,cost,added,added_bad,removed,changed\n";
    sample<<"file,page";for(auto method:label)sample<<','<<method;sample<<'\n';
    for(int k=1;k<argc;++k){
        fs::path file=argv[k];auto name=file.filename().string();
        for(int shift:{0,2048}){
            std::ifstream in(file,std::ios::binary);
            if(!in) throw std::runtime_error("open");
            long long pages=0,bytes=0,base=0;
            Stat stats[METHODS_FROZEN];
            char p[PAGE];
            int full=int(fs::file_size(file)/PAGE),sample_index=0;
            while(in.read(p,!pages&&shift?shift:PAGE),in.gcount()){
                int n=int(in.gcount());
                bool log=shift==0 && sample_index<128 && pages==(2*sample_index+1)*full/256;
                if(log)sample<<name<<','<<pages+1;
                ++pages;bytes+=n;
                int size[33]{},pass[33]{},old=0;
                size[0]=compress_checked(p,n,0);base+=size[0];
                if(n!=PAGE)continue;
                Counts c=pv::count<true>(p);
                for(int j=0;j<METHODS_FROZEN;++j){
                    int s=pick(Rule(j),c,p);
                    if(s && !pass[s])pass[s]=accept(p,s)?1:-1;
                    if(pass[s]<0)s=0;
                    if(!j)old=s;
                    if(s && !size[s])size[s]=compress_checked(p,n,s);
                    stats[j].add(s,old,size[0]-size[s]-(s!=0));
                    if(log)sample<<','<<s;
                }
                if(log){sample<<'\n';++sample_index;}
            }
            if(!in.eof() || uintmax_t(bytes)!=fs::file_size(file))throw std::runtime_error("read");
            for(int j=0;j<METHODS_FROZEN;++j){
                auto& t=stats[j];
                out<<name<<','<<label[j]<<','<<shift<<','<<bytes<<','<<pages<<','<<base<<','<<t.saved<<','<<t.selected<<','<<t.bad<<','<<t.cost<<','<<t.added<<','<<t.added_bad<<','<<t.removed<<','<<t.changed<<'\n';
            }
            out.flush(); std::cout<<name<<" "<<shift<<std::endl;
        }
    }
    return 0;
}
