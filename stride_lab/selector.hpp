#pragma once
#include "page.hpp"
#include <immintrin.h>
#include <algorithm>

namespace stride {
constexpr int OFF[] = {128,704,1280,1856,2176,2752,3328,3904};
using vec = __m256i;
inline vec load(const char *p) {return _mm256_loadu_si256(reinterpret_cast<const vec*>(p));}
inline vec eq(vec a,vec b){return _mm256_cmpeq_epi8(a,b);}
inline vec splat(int a){return _mm256_set1_epi8(char(a));}
inline int count(vec x){return __builtin_popcount(unsigned(_mm256_movemask_epi8(x)));}
struct Sample {
    const char *p;
    vec a[8];
    explicit Sample(const char *data):p(data) {
        for(int i=0;i<8;i++) a[i]=load(p+OFF[i]);
    }
    int hits(int d) const {
        int n=0;
        #pragma GCC unroll 8
        for(int i=0;i<8;i++) n+=count(eq(a[i],load(p+OFF[i]+d)));
        return n;
    }
    int ascii() const {
        int n=0;
        for(auto x:a){
            vec printable=_mm256_and_si256(_mm256_cmpgt_epi8(x,splat(31)),_mm256_cmpgt_epi8(splat(127),x));
            vec ws=_mm256_and_si256(_mm256_cmpgt_epi8(x,splat(8)),_mm256_cmpgt_epi8(splat(14),x));
            n+=count(_mm256_or_si256(printable,ws));
        }
        return n;
    }
    int freq(int c) const {
        int n=0; for(auto x:a)n+=count(eq(x,splat(c))); return n;
    }
    struct Evidence{int runs=0, edges=0, windows=0;};
    Evidence evidence(int d) const {
        Evidence e;
        for(int i=0;i<8;i++){
            const char *b=p+OFF[i];
            vec x=a[i];
            vec repeated=_mm256_and_si256(eq(x,load(b-d)),
                         _mm256_and_si256(eq(x,load(b+d)),eq(x,load(b+2*d))));
            vec flat=_mm256_and_si256(eq(x,load(b-1)),eq(x,load(b+1)));
            int n=count(repeated);
            e.runs+=n;
            e.edges+=count(_mm256_andnot_si256(flat,repeated));
            e.windows+=n>=3;
        }
        return e;
    }
    int text() const {
        int commas=freq(','),tabs=freq(9);
        if(commas+tabs<8 && freq('0')<40)return 0;
        if(commas>=18 && freq('x')>=20){
            int d=5,m=hits(5);
            for(int j=6;j<=8;j++){
                int v=hits(j);
                if(v>m){m=v;d=j;}
            }
            if(m>=80 && hits(1)<(d==6?20:42) && m<195 && evidence(d).edges>=38)return d;
            return 0;
        }
        if(commas+tabs>36 || hits(1)>60)return 0;
        // Two consecutive newlines nominate a record length, checked page-wide.
        auto first=static_cast<const char*>(std::memchr(p+2048,10,64));
        if(!first)return 0;
        auto next=static_cast<const char*>(std::memchr(first+1,10,64));
        if(!next)return 0;
        int d=int(next-first);
        if(d<16 || (d>32 && d%2))return 0;
        auto e=evidence(d);
        if(e.edges<116)return 0;
        if(tabs>=8 && freq('x')>=8)return d<=32?d:d/2;
        if(d>32) {
            if(e.runs>=208)return 0;
            for(int j=4;j<=32;j++)if(hits(j)>=66)return d/2;
        }else if(e.edges>=148 && e.runs>=206)return d;
        return 0;
    }
    int choose(int mode=2) const {
        int printable=ascii();
        if(printable>=240) return (mode>=2 && printable==256)?text():0;
        if(printable>=150 && !freq(0)){
            int high=0;
            for(auto x:a)high+=count(x);
            if(high<20)return 0;
        }
        int h[33]{},total=0,top=2;
        for(int j=1;j<=32;j++){
            h[j]=hits(j);
            total+=h[j];
            if(j>2 && h[j]>h[top])top=j;
        }
        int peak=h[top];
        if(peak<32 || (printable>=150 && h[2]+12<peak))return 0;
        int d=top;
        for(int j=2;j<top;j++)
            if(h[j]>=peak-12 && top%j==0){d=j;break;}
        if(mode==0)return peak>=100 && peak>h[1]+22 && peak*32>=total+1280?d:0;
        auto e=evidence(d);
        if(e.windows>=5 && (
           (d==2 && h[2]>=76 && h[2]-h[1]>=48 && e.edges>=50)
        || (e.edges>=54 && e.runs*4>=h[d]*3 && (d<=16 || h[d]>=166 || e.edges>=100))
        || (h[d]>=176 && e.runs*8>=h[d]*7 && e.edges>=32)
        || (total<192 && e.edges>=18))) return d;
        if(mode>=2 && peak>=125 && total>=2048){
            int best=0,m=peak+16;
            for(int j=34;j<=64;j+=2){
                int v=hits(j);
                if(v>m){m=v;best=j;}
            }
            if(best && h[best/2]>=130 && evidence(best).edges>=52) return best/2;
        }
        return 0;
    }
};
}
inline int decide(const char *p,int n,int mode=2){
    return n==PAGE?stride::Sample(p).choose(mode):0;
}
