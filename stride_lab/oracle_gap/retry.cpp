#include "../pair_votes/pairs.hpp"
#include <iostream>
#include <filesystem>
#include <fstream>
#include <array>
namespace fs=std::filesystem;
using Row=std::array<uint16_t,33>;
struct S {
    long long n=0,saved=0,bad=0,cost=0,checked=0,optimal=0,two=0,probes=0;
    void put(int s,const Row&r){
        if(!s)return;
        int g=int(r[0])-r[s]-1;
        ++n;saved+=g;bad+=(g<0);cost+=std::max(0,-g);two+=s==2;
        optimal+=(r[s]==*std::min_element(r.begin()+2,r.end()) && g>=0);
    }
};
int main(int argc,char** argv){
    std::ofstream detail("oracle_gap/retry_details.csv");
    detail<<"file,page,winner,second,score,score2,H,R,E,H2,R2,E2,original_size,second_size,oracle_stride,oracle_size\n";
    std::cout<<"file,method,added,saved,bad,cost,checked,optimal,two,probes\n";
    for(int k=1;k<argc;++k){
        fs::path file=argv[k];auto name=file.filename().string();
        std::ifstream in(file,std::ios::binary), truth(fs::path("cache")/(name+".u16"),std::ios::binary);
        if(!in||!truth) throw std::runtime_error("missing files");
        char p[4096];Row r;S st[5];
        int page=0;
        while(in.read(p,4096)){
            ++page;
            if(!truth.read((char*)r.data(),sizeof(Row)))throw std::runtime_error("missing oracle");
            int d=r[1]; if(d && pv::accept(p,d))continue;
            auto c=pv::count<true>(p);
            if(!d){
                pv::Best b;
                for(int s=2;s<=32;s++) b.add(s,double(c.a[s])/pv::den.a[s]);
                if(b.pass())throw std::runtime_error("mismatch");
                if(c.w[b.d]*2>=pv::den.w[b.d]){
                    st[4].checked++;st[4].probes++;
                    if(pv::accept(p,b.d))st[4].put(b.d,r);
                }
                continue;
            }
            for(int m=0;m<4;m++){
                int steps[32],n=0;
                for(int s=2;s<=32;s++){
                    if(s==d||2*c.a[s]<pv::den.a[s])continue;
                    if(m!=3 && d%s)continue;
                    steps[n++]=s;
                }
                if(!n)continue;
                st[m].checked++;
                if(m!=2)std::sort(steps,steps+n,[&](int a,int b){
                    int diff=c.a[a]*pv::den.a[b]-c.a[b]*pv::den.a[a];
                    return diff?diff>0:a<b;
                });
                for(int j=0;j<n;++j){
                    ++st[m].probes;
                    if(pv::accept(p,steps[j])){
                        int s=steps[j];
                        st[m].put(s,r);
                        if(m==2){
                            int best=0;
                            auto size=[&](int i){return int(r[i])+(i!=0);};
                            for(int t=2;t<=32;++t) if(size(t)<size(best))best=t;
                            stride::Sample q(p);
                            auto a=q.evidence(d), b=q.evidence(s);
                            detail<<name<<','<<page<<','<<d<<','<<s<<','<<double(c.a[d])/pv::den.a[d]<<','<<double(c.a[s])/pv::den.a[s]
                                <<','<<q.hits(d)<<','<<a.runs<<','<<a.edges<<','<<q.hits(s)<<','<<b.runs<<','<<b.edges
                                <<','<<size(0)<<','<<size(s)<<','<<best<<','<<size(best)<<'\n';
                        }
                        break;
                    }
                    if(m==0||m==2)break;
                }
            }
        }
        if(!in.eof())throw std::runtime_error("read");
        for(int m=0;m<5;++m) {
            const char *names[]={"best_divisor","all_divisors","smallest_divisor","all_valid","same_inside"};
            auto&x=st[m];
            std::cout<<name<<','<<names[m]<<','<<x.n<<','<<x.saved<<','<<x.bad<<','<<x.cost<<','<<x.checked<<','<<x.optimal<<','<<x.two<<','<<x.probes<<'\n';
        }
    }
}
