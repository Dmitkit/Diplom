#include "pairs.hpp"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <stdexcept>
using namespace pv;
namespace fs=std::filesystem;
using Row=std::array<uint16_t,33>;
constexpr const char* names[]={
   "original","quarter","inside","split16","weighted","adjusted","adjust_split","fallback","fallback_adj","double","split_double","fallback_double","winner","agree","gap","discount","agree_gap","agree_discount","inside_gap","winner_adj","gap_size","agree_size","adj_size","winner_adj_size","conf","conf_gap","conf_scale","conf_lb","lb_gap","lb_scale","raw_4","four_bound","half_bound","adaptive4","weighted4","gap4","lb_inside","lb_agree","lb_strict","lb_lift","lb_var","lb_strong","b_majority","b_inside","b_gap","b_lift","b_var","b_scale","b_scale_raw","b_none","b_mode","b_average","b_se","b_cross","isolated","isolated_size","threshold_only","half_penalty","double_penalty"
};
constexpr int METHODS=std::size(names);
using Choices=std::array<int,METHODS>;
Choices choose(const Counts &c,const char* p){
    Best half_penalty,double_penalty,conf,all,inside,split,mix,adj,splitAdj,doubled,sd;
    for(int s=2;s<=32;++s){
        int w=c.w[s],a=c.a[s],n=den.w[s],m=den.a[s];
        double u=double(w)/n,v=double(a)/m;
        double iw=adjusted(w,n,c.nw,WITHIN),ia=adjusted(a,m,c.na,TOTAL);
        double penalty=.5/std::sqrt(double(m));
        half_penalty.add(s,v-.5*penalty);
        double_penalty.add(s,v-2*penalty);
        conf.add(s,v-penalty);
        all.add(s,v);inside.add(s,u);split.add(s,s<=16?u:v);
        mix.add(s,double(64*w+s*(a-w))/(64*n+s*(m-n)));
        adj.add(s,iw);splitAdj.add(s,s<=16?iw:ia);
        if(w*(WITHIN-n)>=2*n*(c.nw-w)){
            doubled.add(s,u);if(s<=16)sd.add(s,u);
        }
        if(s>16 && a*(TOTAL-m)>=2*m*(c.na-a))sd.add(s,v);
    }
    int old=all.pass();

    int s=all.d;
    double u=double(c.w[s])/den.w[s],x=double(c.a[s]-c.w[s])/(den.a[s]-den.w[s]);
    int same=inside.d==s?s:0;
    int w=inside.d;
    double z=double(c.a[w]-c.w[w])/(den.a[w]-den.w[w]);
    auto rescue=[&](int t,bool pass){return old?old:(t<=16&&pass?t:0);};

    int best=conf.d;
    double raw=double(c.a[best])/den.a[best];
    double iw=double(c.w[best])/den.w[best],xb=double(c.a[best]-c.w[best])/(den.a[best]-den.w[best]);
    bool gap=best<=16 && iw-xb>=.5;
    bool scale=best<=16 && iw-xb>=.5*(1.-1./best);
    double b=0;
    if(raw>=.5 || best<=16){
        for(int i=1;i<=3;i++){
            const char *q=p+1024*i;
            using namespace stride;
            uint64_t mask=uint32_t(_mm256_movemask_epi8(eq(load(q),load(q+best))));
            mask|=uint64_t(uint32_t(_mm256_movemask_epi8(eq(load(q+32),load(q+best+32)))))<<32;
            uint64_t four=mask&(mask>>1)&(mask>>2)&(mask>>3);
            b+=__builtin_popcountll(four);
        }
        b/=183.;
    }
    auto take=[&](bool ok){return ok?best:0;};
    bool ok=raw>=.5||scale;

    double adj_w=adjusted(c.w[best],den.w[best],c.nw,WITHIN);
    bool small=best<=16;
    double bound=conf.value;
    double lower=iw-.5/std::sqrt(double(den.w[best]));
    double limit=.5*(1.-1./best);
    bool conservative=bound>=.5;
    bool within_ok=small&&lower>=.5;
    bool majority=small&&iw>=.5;
    bool agree_in=small && inside.d==best && lower>=.5 && iw-xb>=.5;
    bool gap_ok=small && lower-xb>=.5;
    bool lift=small && adj_w>=limit;
    bool var=small && lower-xb>=limit;
    bool strong=small && lower>=.5 && iw>=.5+.5*xb;
    return {old,all.pass(0.25),inside.pass(),split.pass(),mix.pass(),adj.pass(),splitAdj.pass(),
        old?old:inside.pass(),old?old:adj.pass(),doubled.pass(),sd.pass(),old?old:doubled.pass(),
        rescue(s,u>=.5), rescue(same,u>=.5),rescue(s,u>=.5+x),rescue(s,u>=.5+.5*x),
        rescue(same,u>=.5+x),rescue(same,u>=.5+.5*x),rescue(w,inside.value>=.5+z),
        rescue(s,adjusted(c.w[s],den.w[s],c.nw,WITHIN)>=.5),
        rescue(s, u-x>=.5*(1.-1./s)),rescue(same, u-x>=.5*(1.-1./s)),
        rescue(adj.d,adj.value>=.5*(1.-1./adj.d)),
        rescue(s,adjusted(c.w[s],den.w[s],c.nw,WITHIN)>=.5*(1.-1./s)),
         take(raw>=.5),take(raw>=.5||gap),take(ok),conf.pass(),take(conf.value>=.5||gap),take(conf.value>=.5||scale),
         take(ok&&b<.5),take(ok&&b<raw),take(ok&&2*b<raw),take(raw>=.5+.5*b || (scale && iw-xb>=.5*(1.-1./best)+.5*b)),
         take(ok&&b<.75*std::max(raw,iw)),take((raw>=.5||gap)&&b<.5),
 take(conservative||within_ok), take(conservative||agree_in),take(conservative||gap_ok),
 take(conservative||lift),take(conservative||var),take(conservative||strong),
 take((conservative||majority)&&bound>b),take((conservative||within_ok)&&bound>b),take((conservative||gap_ok)&&bound>b),
 take((conservative||lift)&&bound>b),take((conservative||var)&&bound>b),take((conservative||scale)&&bound>b),
 take((conservative||scale)&&raw>b),take(conservative&&bound>b),
 take((conservative||scale) && (conservative?bound:iw)>b),take((conservative||scale) && b<.5*(raw+iw)),
 take((conservative||scale)&&b<raw-.5/std::sqrt(183.)),take((conservative||scale)&&b<raw-.5/std::sqrt(double(den.w[best]))),
 take(conservative || (small && lower>=.5+xb && xb<=.5/std::sqrt(double(den.a[best]-den.w[best])))),
 take(conservative || (small && lower>=limit && xb<=.5/std::sqrt(double(den.a[best]-den.w[best])))),
        all.value-.5/std::sqrt(double(den.a[s]))>=.5?s:0,half_penalty.pass(),double_penalty.pass()};
}
struct Stat {
    long long saved=0, selected=0, bad=0, cost=0, added=0, addedbad=0, addedcost=0, gained=0, lost=0, changed=0, removed=0;
    void add(int d,int old,const Row& row){
        auto gain=[&](int s){return s?int(row[0])-row[s]-1:0;};
        int x=gain(d),delta=x-gain(old);
        saved+=x;selected+=d>0;bad+=x<0;cost+=std::max(0,-x);
        if(d && !old){++added;addedbad+=x<0;addedcost+=std::max(0,-x);}
        gained+=std::max(0,delta);lost+=std::max(0,-delta);
        changed+=d&&old&&d!=old;removed+=!d&&old;
    }
};
int main(int argc,char** argv){
    std::ofstream out("pair_votes/results.csv");
    out<<"file,method,bytes,pages,oracle,saved,selected,bad,cost,added,added_bad,added_cost,gained,lost,changed,removed\n";
    for(int k=1;k<argc;++k){
        fs::path file=argv[k];auto name=file.filename().string();
        std::ifstream in(file,std::ios::binary),truth(fs::path("cache")/(name+".u16"),std::ios::binary);
        if(!in||!truth)throw std::runtime_error("file");
        long long pages=0,bytes=0,oracle=0;
        Stat stats[METHODS];
        char p[4096]; Row row;
        while(in.read(p,4096),in.gcount()){
            int n=int(in.gcount());
            if(!truth.read((char*)row.data(),sizeof(Row)))throw std::runtime_error("short cache");
            ++pages;bytes+=n;oracle+=std::max(0,int(row[0])-*std::min_element(row.begin()+2,row.end())-1);
            Choices v{};
            if(n==4096){
                Counts c=pv::count<true>(p);v=choose(c,p);
                if(v[0]!=row[1])throw std::runtime_error("different original vote");
                int passed[33]={};
                for(int& s:v) if(s){
                    if(!passed[s])passed[s]=pv::accept(p,s)?1:-1;
                    if(passed[s]<0)s=0;
                }
            }
            for(int i=0;i<METHODS;++i)stats[i].add(v[i],v[0],row);
        }
        if(!in.eof()||truth.peek()!=EOF)throw std::runtime_error("input/cache mismatch");
        for(int i=0;i<METHODS;++i){
            auto& t=stats[i];
            out<<name<<','<<names[i]<<','<<bytes<<','<<pages<<','<<oracle<<','<<t.saved<<','<<t.selected<<','<<t.bad<<','<<t.cost<<','<<t.added<<','<<t.addedbad<<','<<t.addedcost<<','<<t.gained<<','<<t.lost<<','<<t.changed<<','<<t.removed<<'\n';
        }
        out.flush();std::cout<<name<<std::endl;
    }
    return 0;
}
