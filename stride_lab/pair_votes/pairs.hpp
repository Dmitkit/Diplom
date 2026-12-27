#pragma once
#include "../selector.hpp"
#include <array>
#include <algorithm>
#include <cmath>

namespace pv {
constexpr int N=64, LAST=32, WITHIN=3*N*(N-1)/2, TOTAL=192*191/2;
struct Counts {
    int w[33]{}, a[33]{}, nw=0, na=0;
};
struct Layout {
    Counts possible;
    // Ranges of absolute pair distances: no pairs in the gaps.
    int first[33][2]{};
    Layout(){
        int h[2112]{};
        for(int i=0;i<192;++i) for(int j=0;j<i;++j){
            int d=(i/64-j/64)*1024+i%64-j%64;
            h[d]++;
        }
        possible.nw=WITHIN; possible.na=TOTAL;
        for(int s=2;s<=LAST;++s){
            for(int d=s;d<2112;d+=s){
                possible.a[s]+=h[d];
                if(d<N) possible.w[s]+=h[d];
            }
            for(int k=1;k<=2;++k) first[s][k-1]=((1024*k-63+s-1)/s)*s;
        }
    }
};
inline const Layout layout;
inline const Counts &den=layout.possible;

// Count pairs in a whole diagonal at once. Unrelated bytes beyond 64 are masked.
inline int diagonal(const char *a, const char *b, int length) {
    using namespace stride;
    unsigned bits=unsigned(_mm256_movemask_epi8(eq(load(a),load(b))));
    if(length<=32) return __builtin_popcount(bits & (~0u>>(32-length)));
    unsigned hi=unsigned(_mm256_movemask_epi8(eq(load(a+32),load(b+32))));
    return __builtin_popcount(bits)+__builtin_popcount(hi & (~0u>>(64-length)));
}
template<bool All> inline Counts count(const char* page){
    Counts c;
    int hist[All?2112:64];
    const char *x=page+1024,*y=page+2048,*z=page+3072;
    for(int d=1;d<N;++d){
        int n=N-d;
        hist[d]=diagonal(x,x+d,n)+diagonal(y,y+d,n)+diagonal(z,z+d,n);
        c.nw+=hist[d];
    }
    c.na=c.nw;
    if constexpr(All) for(int delta=-63;delta<=63;++delta){
        int l=std::max(0,-delta),r=std::max(0,delta),n=N-std::abs(delta);
        hist[1024+delta]=diagonal(x+l,y+r,n)+diagonal(y+l,z+r,n);
        hist[2048+delta]=diagonal(x+l,z+r,n);
        c.na+=hist[1024+delta]+hist[2048+delta];
    }
    for(int s=2;s<=LAST;++s){
        for(int d=s;d<64;d+=s)c.w[s]+=hist[d];
        c.a[s]=c.w[s];
        if constexpr(All) for(int k=1;k<=2;++k)
            for(int d=layout.first[s][k-1];d<1024*k+64;d+=s)c.a[s]+=hist[d];
    }
    return c;
}

struct Best {
    double value=-1;
    int d=0;
    void add(int s,double v){if(v>value){value=v;d=s;}}
    int pass(double t=0.5)const{return value>=t?d:0;}
};
inline double adjusted(int v,int n,int totalMatches,int totalPossible){
    // Background = equality rate for otherwise identical pairs not voting for s.
    const double bg=double(totalMatches-v)/(totalPossible-n);
    return bg==1.0 ? 0. : (double(v)/n-bg)/(1.-bg);
}
inline bool accept(const char* p,int d){
    if(!d)return false;
    using namespace stride;
    int hits=0,runs=0,edges=0;
    for(int i=0;i<8;i++){
        const char* b=p+OFF[i];
        vec x=load(b), pair=eq(x,load(b+d));
        vec four=_mm256_and_si256(pair,_mm256_and_si256(eq(x,load(b-d)),eq(x,load(b+2*d))));
        vec flat=_mm256_and_si256(eq(x,load(b-1)),eq(x,load(b+1)));
        hits+=stride::count(pair); runs+=stride::count(four); edges+=stride::count(_mm256_andnot_si256(flat,four));
    }
    return 4*runs>=3*hits && edges>=54;
}
}
