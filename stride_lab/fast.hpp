#pragma once
#include "page.hpp"
#include <algorithm>

#include <immintrin.h>
// Transpose 8 x 8 tiles. The final partial row may contribute one
// extra byte to each of the first n % S lanes.
template<int S>
inline void tile_shuffle(const char *src,char *out){
    constexpr int rows=PAGE/S, extra=PAGE%S, full=rows/8*8;
    for(int col=0;col<S;col+=8){
        char *lane[8];
        for(int j=0;j<8;j++)lane[j]=out+rows*(col+j)+std::min(extra,col+j);
        for(int r=0;r<full;r+=8){
            __m128i x[8],u[4],v[4],w[4];
            for(int j=0;j<8;j++)x[j]=_mm_loadl_epi64(reinterpret_cast<const __m128i*>(src+(r+j)*S+col));
            for(int j=0;j<4;j++)u[j]=_mm_unpacklo_epi8(x[2*j],x[2*j+1]);
            for(int j=0;j<2;j++){
                v[j*2]=_mm_unpacklo_epi16(u[2*j],u[2*j+1]);
                v[j*2+1]=_mm_unpackhi_epi16(u[2*j],u[2*j+1]);
            }
            for(int j=0;j<2;j++){
                w[j*2]=_mm_unpacklo_epi32(v[j],v[j+2]);
                w[j*2+1]=_mm_unpackhi_epi32(v[j],v[j+2]);
            }
            for(int j=0;j<4;j++){
                _mm_storel_epi64(reinterpret_cast<__m128i*>(lane[j*2]+r),w[j]);
                _mm_storel_epi64(reinterpret_cast<__m128i*>(lane[j*2+1]+r),_mm_srli_si128(w[j],8));
            }
        }
        for(int j=0;j<8;j++)
            for(int r=full;r<rows+(col+j<extra);r++)lane[j][r]=src[r*S+col+j];
    }
}
inline void fast_shuffle(const char *p,char *out,int s){
    switch(s){
    case 2:
        for(int i=0;i<PAGE;i+=32){
            auto a=_mm_loadu_si128(reinterpret_cast<const __m128i*>(p+i));
            auto b=_mm_loadu_si128(reinterpret_cast<const __m128i*>(p+i+16));
            auto mask=_mm_set1_epi16(255);
            auto lo=_mm_packus_epi16(_mm_and_si128(a,mask),_mm_and_si128(b,mask));
            auto hi=_mm_packus_epi16(_mm_srli_epi16(a,8),_mm_srli_epi16(b,8));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(out+i/2),lo);
            _mm_storeu_si128(reinterpret_cast<__m128i*>(out+PAGE/2+i/2),hi);
        }
        return;
    case 8:return tile_shuffle<8>(p,out);
    case 16:return tile_shuffle<16>(p,out);
    case 24:return tile_shuffle<24>(p,out);
    case 32:return tile_shuffle<32>(p,out);
    default:shuffle(p,out,PAGE,s);
    }
}
