#include "encoder.hpp"

// Caller supplies non-overlapping input and destination buffers.
// enable == 0 is the like-for-like LZ4 control.
extern "C" __declspec(dllexport)
size_t encode_pages(const char *p, size_t n, char *out, size_t capacity,
                    int enable, int acceleration) noexcept {
    if(!p || !out || acceleration<1 || acceleration>65537) return 0;
    size_t written=0;
    try {
        while(n){
            if(capacity-written<CAP+3) return 0;
            const int size=int(std::min<size_t>(PAGE,n));
            written+=encode(p,size,out+written,enable?2:-2,acceleration,nullptr);
            n-=size;
            p+=size;
        }
    } catch(...) {return 0;}
    return written;
}
