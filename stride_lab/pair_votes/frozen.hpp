#pragma once
#include "pairs.hpp"

namespace pv {
enum Rule { ORIGINAL, CONF, SPLIT, WEAK, AGREE, SCALE, FOUR, STRONG, METHODS_FROZEN };
inline constexpr const char *label[]={"original","conf_lb","split16","weak_cross","lb_agree","lb_scale","b_scale","double_penalty"};
inline const auto penalty=[](){
    std::array<double,33> p{};
    for(int s=2;s<=32;++s) p[s]=.5/std::sqrt(double(den.a[s]));
    return p;
}();

// Experimental comparison with existing 4-byte matches at distance s before shuffle.
inline double raw_four(const char* p,int s){
    int h=0;
    for(int i=1;i<=3;i++){
        const char *q=p+1024*i;
        using namespace stride;
        uint64_t mask=uint32_t(_mm256_movemask_epi8(eq(load(q),load(q+s))));
        mask|=uint64_t(uint32_t(_mm256_movemask_epi8(eq(load(q+32),load(q+s+32)))))<<32;
        h+=__builtin_popcountll(mask&(mask>>1)&(mask>>2)&(mask>>3));
    }
    return h/183.;
}

template<Rule R> inline int proposal(const Counts& c,const char* p){
    Best best,within;
    for(int s=2;s<=32;++s){
        double score=double(c.a[s])/den.a[s];
        if constexpr(R==ORIGINAL) best.add(s,score);
        else if constexpr(R==SPLIT)best.add(s,s<=16?double(c.w[s])/den.w[s]:score);
        else if constexpr(R==STRONG)best.add(s,score-2*penalty[s]);
        else best.add(s,score-penalty[s]);
        if constexpr(R==AGREE)within.add(s,double(c.w[s])/den.w[s]);
    }
    if constexpr(R==ORIGINAL || R==SPLIT || R==CONF || R==STRONG)return best.pass();
    const int s=best.d;
    bool ok=best.value>=.5;
    if(!ok && s<=16){
        double in=double(c.w[s])/den.w[s];
        int cross=c.a[s]-c.w[s], nout=den.a[s]-den.w[s];
        double out=double(cross)/nout;
        if constexpr(R==WEAK) ok=256*cross<=nout && in-.5/std::sqrt(double(den.w[s]))>=.5;
        if constexpr(R==AGREE)ok=within.d==s && in-.5/std::sqrt(double(den.w[s]))>=.5 && in-out>=.5;
        if constexpr(R==SCALE||R==FOUR)ok=in-out>=.5*(1.-1./s);
    }
    if constexpr(R==FOUR)if(ok && best.value<=raw_four(p,s))return 0;
    return ok?s:0;
}
inline int pick(Rule r,const Counts& c,const char* p){
    switch(r){
        case ORIGINAL:return proposal<ORIGINAL>(c,p);
        case CONF:return proposal<CONF>(c,p);
        case SPLIT:return proposal<SPLIT>(c,p);
        case WEAK:return proposal<WEAK>(c,p);
        case AGREE:return proposal<AGREE>(c,p);
        case SCALE:return proposal<SCALE>(c,p);
        case FOUR:return proposal<FOUR>(c,p);
        case STRONG:return proposal<STRONG>(c,p);
        default:return 0;
    }
}
inline int encode_rule(Rule r,const char* p){
    int s=pick(r,pv::count<true>(p),p);
    return accept(p,s)?s:0;
}
}
