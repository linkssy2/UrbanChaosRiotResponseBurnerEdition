// Compare the generated archive checksum against the original guest leaf.
#define NOMINMAX
#include <windows.h>
#include "cpu/x86_ops.h"
#include "kernel/memory.h"
#include "../common/xbe_input_memory.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif

namespace {
constexpr uint32_t bytes=0x40000, stack=0x12000, input=0x20000;
uint32_t denied=0, probes=0, rejected=0;
}

bool mem::IsCommitted(uint32_t page) {
    ++probes;
    if (page==denied) { ++rejected; return false; }
    return page<bytes;
}

#undef X86_FUNC
#define X86_FUNC(name) extern "C" __attribute__((noinline)) void name(X86Context& __restrict ctx,uint8_t* base)
/* Before */
/* After */

namespace {
uint32_t Random() {
    static uint32_t state=0x2368e0;
    state^=state<<13; state^=state>>17; state^=state<<5;
    return state;
}
void Check(bool ok, const char* what) {
    if (!ok) { std::fprintf(stderr,"FAIL 2368E0 %s\n",what); std::abort(); }
}
uint8_t* Image() {
    auto* p=static_cast<uint8_t*>(VirtualAlloc(nullptr,bytes+4096,MEM_RESERVE,PAGE_NOACCESS));
    Check(p && VirtualAlloc(p,bytes,MEM_COMMIT,PAGE_READWRITE)==p,"guest image with guard");
    return p;
}
void Args(uint8_t* base, uint32_t sp, uint32_t seed, uint32_t ptr, uint32_t n) {
    X86_MEM32(sp)=0x345678;
    X86_MEM32(sp+4)=seed;
    X86_MEM32(sp+8)=ptr;
    X86_MEM32(sp+12)=n;
}
void Compare(uint8_t* base, uint8_t* copy, uint32_t seed, uint32_t ptr, uint32_t n) {
    X86Context a,b;
    for (size_t j=0;j<sizeof(a);++j) reinterpret_cast<unsigned char*>(&a)[j]=uint8_t(Random());
    a.esp=stack+(Random()&3);
    const auto sp=a.esp;
    std::memcpy(&b,&a,sizeof(a));
    Args(base,sp,seed,ptr,n);
    std::memcpy(copy,base,bytes);
    Before(a,base);
    After(b,copy);
    Check(a.esp==sp+4,"cdecl return");
    Check(!std::memcmp(&a,&b,sizeof(a)),"registers, flags and context");
    Check(!std::memcmp(base,copy,bytes),"stack and guest image");
}
long long Time(X86Func* fn, uint8_t* base, unsigned n, unsigned count, uint64_t& sum) {
    X86Context ctx{};
    Args(base,stack,1,input+3,n);
    const auto begin=std::chrono::steady_clock::now();
    for (unsigned i=0;i<count;++i) {
        ctx.esp=stack;
        X86_MEM32(stack+4)=i+1;
        fn(ctx,base);
        sum+=ctx.eax;
    }
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-begin).count();
}
}

int main(int argc,char** argv) {
    auto* a=Image();
    auto* b=Image();
    unsigned cases=0;
    for (unsigned mode : {0u,1u,2u}) {
        for (uint32_t j=0;j<bytes;++j) a[j]=mode==0 ? 0 : mode==1 ? 255 : uint8_t(Random());
        for (unsigned seed : {0u,1u,0xffffffffu,Random()}) {
            for (unsigned n : {0u,1u,15u,16u,17u,48u,63u,64u,65u,79u,80u,81u,255u,256u,
                               4095u,4096u,4097u,5551u,5552u,5553u,5616u,11104u,32768u,65537u}) {
                Compare(a,b,seed,bytes-n,n); // last readable byte followed by a guard page
                Compare(a,b,seed,input+(Random()&15),n);
                cases+=2;
            }
            Compare(a,b,seed,0,5552);
            Compare(a,b,seed,0,0);
            Compare(a,b,seed,0xfff0,1024);
            Compare(a,b,seed,stack-44,128);
            cases+=4;
        }
    }
    for (unsigned i=0;i<192;++i) {
        Compare(a,b,Random(),input+(i&15),Random()%65536);
        ++cases;
    }
    denied=input+4096;
    Compare(a,b,1,input+4090,5552);
    ++cases;
#if defined(__SSE2__) || defined(_M_X64)
    Check(probes>1 && rejected==1,"mapped and denied page checks");
#endif
    denied=0;
    std::printf("PASS 2368E0 %u complete context and guest memory comparisons\n",cases);
    if (argc==2 && !std::strcmp(argv[1],"--bench")) {
        for (unsigned n : {32u,64u,256u,4096u,5552u,32768u}) {
            const unsigned count=(4u<<20)/n;
            for (unsigned i=0;i<10;++i) {
                uint64_t s=0,t=0;
                long long x,y;
                if (i%2) { y=Time(After,a,n,count,t); x=Time(Before,a,n,count,s); }
                else { x=Time(Before,a,n,count,s); y=Time(After,a,n,count,t); }
                Check(s==t,"timed checksums");
                std::printf("%u %.3f %.3f\n",n,double(x)/count,double(y)/count);
            }
        }
    }
    VirtualFree(a,0,MEM_RELEASE);
    VirtualFree(b,0,MEM_RELEASE);
}
