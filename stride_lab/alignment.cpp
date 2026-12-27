#include "selector.hpp"
#include "baseline.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace fs=std::filesystem;
int main(int argc,char **argv){
    const Votes old;
    std::cout<<"file,offset,pages,base,old,new,oracle,old_bad,new_bad,old_cost,new_cost\n";
    for(int k=1;k<argc;k++){
        fs::path file=argv[k];
        std::ifstream in(file,std::ios::binary);
        int available=int(fs::file_size(file)/PAGE)-1;
        if(!in || available<=0)throw std::runtime_error("Need two full pages");
        int pages=std::min(512,available);
        std::vector<char> pairs(pages*PAGE*2);
        // Same starting page for all offsets; no padding or wrapping.
        for(int i=0;i<pages;i++){
            int index=static_cast<int>((2LL*i+1)*available/(2*pages));
            in.seekg(1LL*index*PAGE);
            if(!in.read(pairs.data()+i*2*PAGE,2*PAGE))throw std::runtime_error("read failed");
        }
        for(int off:{0,1,128,512,1024,2048,3072}){
            long long base=0,prev=0,now=0,opt=0,old_bad=0,new_bad=0,old_cost=0,new_cost=0;
            for(int i=0;i<pages;i++){
                auto p=pairs.data()+i*PAGE*2+off;
                int a=old.choose(p),b=decide(p,PAGE);
                int len[33]{},best=CAP;
                char tmp[PAGE],packed[CAP];
                for(int s=0;s<=32;s++){
                    if(s==1)continue;
                    if(s)shuffle(p,tmp,PAGE,s);
                    len[s]=LZ4_compress_default(s?tmp:p,packed,PAGE,CAP);
                    if(!len[s])std::abort();
                    best=std::min(best,len[s]);
                }
                base+=len[0];prev+=len[a];now+=len[b];opt+=best;
                old_bad+=len[a]>len[0];new_bad+=len[b]>len[0];
                old_cost+=std::max(0,len[a]-len[0]);new_cost+=std::max(0,len[b]-len[0]);
            }
            std::cout<<file.filename().string()<<','<<off<<','<<pages<<','<<base<<','<<prev<<','<<now<<','<<opt<<','<<old_bad<<','<<new_bad<<','<<old_cost<<','<<new_cost<<std::endl;
        }
    }
}
