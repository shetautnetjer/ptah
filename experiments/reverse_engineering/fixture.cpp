#include <cstdint>
#include <limits>
extern "C" uint32_t f0(uint32_t x,uint32_t y){return x<=1000000u&&y<=1000000u-x?1u:0u;}
extern "C" uint32_t f1(uint32_t x,uint32_t y){return y!=0 ? x/y + uint32_t(x%y!=0) : 0xffffffffu;}
extern "C" uint32_t f2(uint32_t x,uint32_t y){return ((x&0x07u)==5u && (y&0x80u)==0u && (x>>8)==(y>>8))?1u:0u;}
extern "C" uint32_t f3(uint32_t x,uint32_t y){return x>y ? (x-y > 255u ? 255u : x-y) : 0u;}
