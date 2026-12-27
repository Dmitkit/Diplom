#pragma once
#include "selector.hpp"
#include "fast.hpp"
#include "baseline.hpp"
#include <lz4hc.h>
#include <stdexcept>

inline const Votes old;
// The two bytes encode compressed length and the presence of a stride.
// The same record layout is used for plain LZ4, without a stride byte.
inline int encode(const char *p,int n,char *dst,int mode,int level,void *state){
    int s=mode>=0 ? decide(p,n,mode) : (mode==-1 && n==PAGE?old.choose(p):0);
    alignas(64) char tmp[PAGE];
    if(s){fast_shuffle(p,tmp,s);p=tmp;dst[2]=char(s);}
    char *payload=dst+2+(s!=0);
    int len=mode==-3 ? LZ4_compress_HC_extStateHC(state,p,payload,n,CAP,level)
                     : LZ4_compress_fast(p,payload,n,CAP,level);
    if(!len)throw std::runtime_error("compress");
    dst[0]=char(len); dst[1]=char((len>>8)|(s?128:0));
    return len+2+(s!=0);
}
