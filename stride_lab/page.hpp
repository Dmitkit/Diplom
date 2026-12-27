#pragma once
#include <cstdint>
#include <cstring>
#include <lz4.h>

using byte_t = unsigned char;
constexpr int PAGE = 4096;
constexpr int CAP = LZ4_COMPRESSBOUND(PAGE);

// Lane order and treatment of a partial last row match stride_norm.shuffle.
inline void shuffle(const char *src, char *dst, int n, int stride) {
    for (int j=0; j<stride; ++j)
        for (int i=j; i<n; i+=stride) *dst++=src[i];
}

inline void unshuffle(const char *src, char *dst, int n, int stride) {
    for (int j=0; j<stride; ++j)
        for (int i=j; i<n; i+=stride) dst[i]=*src++;
}
