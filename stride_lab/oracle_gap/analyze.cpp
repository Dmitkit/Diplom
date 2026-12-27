#include "../pair_votes/pairs.hpp"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <array>
namespace fs=std::filesystem;
using Row=std::array<uint16_t,33>;
enum Stage {TAIL, LOW, FRACTION, COUNT, FLAT, HARM, WRONG, EXACT, NUM};
constexpr const char* names[]={"tail","low","fraction","count","flat","harm","wrong","exact"};
struct Evidence{
    int h=0,r=0,e=0;
    Stage stage()const{
        if(4*r<3*h)return FRACTION;
        if(r<54)return COUNT;
        if(e<54)return FLAT;
        return EXACT;
    }
};
struct T {
    long long pages=0,bytes=0,lz4=0,oracle=0,actual=0,available=0,used=0,harm=0,cost=0,missed=0;
    long long raw=0,thresh=0,chain=0,preflat=0,checks=0,both=0,top=0,topchecks=0;
    long long no_threshold=0,no_threshold_bad=0,no_threshold_cost=0,offered=0,offered_bad=0,offered_cost=0;
    long long top_optimal=0,top_losses=0,skip_loss=0,step_loss=0,cross_loss=0;
    void print(std::ostream& out){
        for(auto v:{pages,bytes,lz4,oracle,actual,available,used,harm,cost,missed,raw,thresh,chain,preflat,checks,both,
                    top,topchecks,no_threshold,no_threshold_bad,no_threshold_cost,offered,offered_bad,offered_cost,
                    top_optimal,top_losses,skip_loss,step_loss,cross_loss})out<<','<<v;
        out<<'\n';
    }
};
void detail(std::ostream& out,int s,const Row& row,const pv::Counts& c,const Evidence& q){
    out<<','<<s<<','<<row[s]+(s!=0)<<','<<c.a[s]<<','<<pv::den.a[s]<<','<<c.w[s]<<','<<pv::den.w[s]
       <<','<<q.h<<','<<q.r<<','<<q.e;
}
int main(int argc,char** argv){
    std::ofstream strides("oracle_gap/strides.csv");
    strides<<"file,stride,pages,ties,oracle,actual,gap,applied,applied_saved,selected_optimal,top_optimal,applied_bad\n";
    std::ofstream out("oracle_gap/stages.csv"), pg("oracle_gap/pages.csv");
    out<<"file,stage,pages,bytes,lz4,oracle,actual,available,used,harm,cost,missed,full,thresh,chain,preflat,checks,both,top,topchecks,no_threshold,no_threshold_bad,no_threshold_cost,offered,offered_bad,offered_cost,top_optimal,top_losses,skip_loss,step_loss,cross_loss\n";
    pg<<"file,page,stage,lz4,actual,oracle,gap";
    for(auto prefix:{"winner","best"})for(auto suffix:{"s","size","votes","N","inside","NI","H","R","E"})pg<<','<<prefix<<'_'<<suffix;
    pg<<",checks,both,topchecks,applied,oracle_choices\n";
    for(int k=1;k<argc;++k){
        fs::path file=argv[k];std::string name=file.filename().string();
        std::ifstream in(file,std::ios::binary), truth(fs::path("cache")/(name+".u16"),std::ios::binary);
        if(!in||!truth)throw std::runtime_error("missing input");
        struct ByStep {long long n=0,ties=0,oracle=0,actual=0,used=0,net=0,optimal=0,top=0,bad=0;};
        ByStep ss[33]; T stats[NUM];long long page=0,bytes=0;
        Row row;char p[PAGE];
        while(in.read(p,PAGE),in.gcount()){
            int n=int(in.gcount());++page;bytes+=n;
            if(!truth.read((char*)row.data(),sizeof(Row)))throw std::runtime_error("short cache");
            auto gain=[&](int s){return s ? int(row[0])-row[s]-1 : 0;};
            int best=0,win=0,d=0;
            int byScore=0,byChain=0,byCount=0,byBoth=0,byChecks=0;
            for(int s=2;s<=32;++s)if(gain(s)>gain(best))best=s;
            Evidence ev[33]{};pv::Counts c{};Stage reason=TAIL;
            if(n==PAGE){
                c=pv::count<true>(p);pv::Best b;stride::Sample sample(p);
                for(int s=2;s<=32;++s)b.add(s,double(c.a[s])/pv::den.a[s]);
                win=b.value>0?b.d:0;
                if(b.pass()!=row[1])throw std::runtime_error("baseline mismatch");
                for(int s=2;s<=32;++s){
                    int g=gain(s);if(g<=0 && s!=win)continue;
                    auto u=sample.evidence(s);ev[s]={sample.hits(s),u.runs,u.edges};
                    bool qualified=2*c.a[s]>=pv::den.a[s];
                    if(qualified)byScore=std::max(byScore,g);
                    if(ev[s].stage()!=FRACTION)byChain=std::max(byChain,g);
                    if(4*ev[s].r>=3*ev[s].h&&ev[s].r>=54)byCount=std::max(byCount,g);
                    if(ev[s].stage()==EXACT){
                        byChecks=std::max(byChecks,g);
                        if(qualified)byBoth=std::max(byBoth,g);
                    }
                }
                reason=b.pass()?ev[win].stage():LOW;
                if(reason==EXACT){
                    d=win;
                    if(gain(d)<0)reason=HARM;
                    else if(gain(d)<gain(best))reason=WRONG;
                }
            }
            int o=gain(best),a=gain(d),gap=o-a;
            int w=gain(win),freeTop=ev[win].stage()==EXACT?w:0;
            if(a>byBoth || byBoth>byChecks || byChecks>byCount || byCount>byChain || byChain>o || byScore>o || byBoth>byScore)
                throw std::runtime_error("bound");
            T& t=stats[reason];
            ++t.pages;t.bytes+=n;t.lz4+=row[0];t.oracle+=o;t.actual+=a;t.available+=o>0;t.used+=d>0;
            t.harm+=a<0;t.cost+=std::max(0,-a);t.missed+=gap>0;
            t.raw+=n==PAGE?o:0;t.thresh+=byScore;t.chain+=byChain;t.preflat+=byCount;t.checks+=byChecks;t.both+=byBoth;
            t.top+=std::max(0,w);t.topchecks+=std::max(0,freeTop);
            t.no_threshold+=freeTop;t.no_threshold_bad+=freeTop<0;t.no_threshold_cost+=std::max(0,-freeTop);
            t.offered+=w;t.offered_bad+=w<0;t.offered_cost+=std::max(0,-w);
            t.top_optimal+=(o>0&&w==o);t.top_losses+=o-std::max(0,w);
            t.skip_loss+=d?0:o;t.step_loss+=d?o-std::max(0,a):0;
            if(reason==LOW && win && 2*c.w[win]>=pv::den.w[win])t.cross_loss+=std::max(0,freeTop);
            auto& step=ss[best];
            step.n++;step.oracle+=o;step.actual+=a;step.optimal+=a==o;step.top+=w==o;
            ss[d].used++;ss[d].net+=a;ss[d].bad+=a<0;
            int tied=(o==0);
            for(int j=2;j<=32;++j)tied+=(gain(j)==o);
            step.ties+=tied>1;
            if(gap||page==1){
                pg<<name<<','<<page<<','<<names[reason]<<','<<row[0]<<','<<a<<','<<o<<','<<gap;
                detail(pg,win,row,c,ev[win]);detail(pg,best,row,c,ev[best]);
                pg<<','<<byChecks<<','<<byBoth<<','<<std::max(0,freeTop)<<','<<d<<','<<best;
                if(tied>1)for(int j=best+1;j<=32;++j)if(j!=1&&gain(j)==o)pg<<'|'<<j;
                pg<<'\n';
            }
        }
        if(!in.eof()||uintmax_t(bytes)!=fs::file_size(file)||truth.peek()!=EOF)throw std::runtime_error("length");
        for(int i=0;i<NUM;++i){out<<name<<','<<names[i];stats[i].print(out);}
        for(int i=0;i<=32;++i)if(i!=1){
            auto& s=ss[i];strides<<name<<','<<i<<','<<s.n<<','<<s.ties<<','<<s.oracle<<','<<s.actual
               <<','<<s.oracle-s.actual<<','<<s.used<<','<<s.net<<','<<s.optimal<<','<<s.top<<','<<s.bad<<'\n';
        }
        strides.flush();out.flush();pg.flush();std::cout<<name<<std::endl;
    }
    return 0;
}
