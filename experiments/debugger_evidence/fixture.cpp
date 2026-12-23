#include <cstdint>
#include <cstdio>
#include <cstdlib>
#ifndef LIMIT
#define LIMIT 255u
#endif
extern "C" __attribute__((noinline)) uint32_t f3(uint32_t a,uint32_t b) {
  return a>b ? (a-b>LIMIT ? LIMIT : a-b) : 0u;
}
extern "C" __attribute__((noinline)) void probe_point(uint32_t a,uint32_t b,uint32_t result) {
  std::printf("%u %u %u\n",a,b,result);
}
int main(int argc,char** argv) {
  if(argc!=3)return 2;
  auto a=static_cast<uint32_t>(std::strtoull(argv[1],nullptr,10));
  auto b=static_cast<uint32_t>(std::strtoull(argv[2],nullptr,10));
  probe_point(a,b,f3(a,b));
}
