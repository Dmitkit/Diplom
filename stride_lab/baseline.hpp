#pragma once
#include "page.hpp"
// Equivalent to stride_norm.py: for each s, equal bytes vote when positions
// have the same remainder mod s. Adding the previous count counts pairs once.
struct Votes {
    int pos[192], rem[33][192], possible[33]{};
    Votes() {
        for(int i=0;i<192;i++) pos[i]=(1+i/64)*1024+i%64;
        for(int s=2;s<=32;s++){
            int counts[32]{};
            for(int i=0;i<192;i++){
                rem[s][i]=pos[i]%s;
                possible[s]+=counts[rem[s][i]]++;
            }
        }
    }
    int choose(const char *p) const {
        byte_t sample[192], count[32][256];
        for(int i=0;i<192;i++) sample[i]=p[pos[i]];
        int best=0;
        double high=0;
        for(int s=2;s<=32;s++){
            memset(count,0,s*256);
            int v=0;
            for(int i=0;i<192;i++) v+=count[rem[s][i]][sample[i]]++;
            double score=double(v)/possible[s];
            if(score>high){ high=score; best=s; }
        }
        return high>=0.5 ? best : 0;
    }
};
