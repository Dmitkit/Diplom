#include "../pair_votes/pairs.hpp"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <array>
namespace fs=std::filesystem;
using Row=std::array<uint16_t,33>;
struct Stat{
    long long n=0,votes=0,inside=0,below=0,inner_pass=0,top_best=0,multiple=0,smaller=0,feasible=0;
    long long mult_loss=0,second=0,eligible_loss=0,lag[4]{};
};
int hits(const char* x,int d){
    int i=0,n=0;
    for(;i+32<=PAGE-d;i+=32)
        n+=stride::count(stride::eq(stride::load(x+i),stride::load(x+i+d)));
    for(;i<PAGE-d;++i)n+=x[i]==x[i+d];
    return n;
}
int main(int argc,char** argv){
    std::ofstream out("oracle_gap/periods.csv");
    out<<"file,s,pages,within,between,score,below,inner_pass,top_optimal,larger_multiple,proper_divisor,qualified,larger_loss,after_reject,qualified_loss,lag1,lag2,lag3,lag4\n";
    for(int k=1;k<argc;++k){
        fs::path file=argv[k];std::string name=file.filename().string();
        std::ifstream in(file,std::ios::binary), truth(fs::path("cache")/(name+".u16"),std::ios::binary);
        if(!in||!truth)throw std::runtime_error("input");
        char p[PAGE];Row row;Stat stats[33];
        while(in.read(p,PAGE),in.gcount()){
            if(!truth.read((char*)row.data(),sizeof(Row)))throw std::runtime_error("short cache");
            auto gain=[&](int s){return s ? int(row[0])-row[s]-1 : 0;};
            int best=0;
            for(int s=2;s<=32;++s)if(gain(s)>gain(best))best=s;
            if(!best||in.gcount()!=PAGE)continue;
            Stat& t=stats[best];++t.n;
            pv::Counts c=pv::count<true>(p);
            pv::Best b;for(int s=2;s<=32;++s)b.add(s,double(c.a[s])/pv::den.a[s]);
            if(b.pass()!=row[1])throw std::runtime_error("winner");
            int w=b.d,chosen=b.pass()&&pv::accept(p,w)?w:0;
            int loss=gain(best)-gain(chosen);
            t.votes+=c.a[best];t.inside+=c.w[best];
            bool pass=2*c.a[best]>=pv::den.a[best],qual=pass&&pv::accept(p,best);
            t.below+=!pass;t.inner_pass+=!pass&&2*c.w[best]>=pv::den.w[best];
            bool optimal=gain(w)==gain(best);
            t.top_best+=optimal;t.feasible+=qual;
            if(!optimal&&w>best&&w%best==0){++t.multiple;t.mult_loss+=loss;}
            if(!optimal&&w<best&&best%w==0)++t.smaller;
            if(qual){t.eligible_loss+=loss;if(!chosen)t.second+=gain(best);}
            for(int i=1;i<=4;++i)t.lag[i-1]+=hits(p,best*i);
        }
        if(!in.eof()||truth.peek()!=EOF)throw std::runtime_error("length");
        out.precision(12);
        for(int s=2;s<=32;++s){
            Stat& t=stats[s];if(!t.n)continue;
            out<<name<<','<<s<<','<<t.n<<','<<double(t.inside)/(t.n*pv::den.w[s])<<','
               <<double(t.votes-t.inside)/(t.n*(pv::den.a[s]-pv::den.w[s]))<<','<<double(t.votes)/(t.n*pv::den.a[s])
               <<','<<t.below<<','<<t.inner_pass<<','<<t.top_best<<','<<t.multiple<<','<<t.smaller<<','<<t.feasible
               <<','<<t.mult_loss<<','<<t.second<<','<<t.eligible_loss;
            for(int i=1;i<=4;++i)out<<','<<double(t.lag[i-1])/(t.n*(PAGE-i*s));
            out<<'\n';
        }
        std::cout<<name<<std::endl;
    }
}
