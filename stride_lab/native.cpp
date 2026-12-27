#include "selector.hpp"
extern "C" __declspec(dllexport)
void select_pages(const char *p, size_t count, byte_t *out, int mode){
    for(size_t i=0;i<count;i++) out[i]=static_cast<byte_t>(decide(p+i*PAGE,PAGE,mode));
}
