#define NOMINMAX
#include <windows.h>
#include "cpu/x86_ops.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <array>

#undef X86_FUNC
#define X86_FUNC(name) extern "C" __attribute__((noinline)) void name(X86Context& __restrict ctx,uint8_t* base)
/* Before */
/* After */

namespace {
constexpr uint32_t bytes=0x500000, stack=0x14000, st=0x16000, stream=0x17000, input=0x20000;
constexpr uint32_t table=0x18000, dist=0x19000, window=0x30000, end=window+32768;
void Setup(uint8_t* base, unsigned len, unsigned distance, unsigned offset, unsigned reps) {
    X86_MEM32(stack)=0x56789;
    X86_MEM32(stack+4)=X86_MEM32(stack+8)=1;
    X86_MEM32(stack+12)=table;X86_MEM32(stack+16)=dist;
    X86_MEM32(stack+20)=st;X86_MEM32(stack+24)=stream;
    X86_MEM32(st+0x1c)=X86_MEM32(st+0x20)=0;
    X86_MEM32(st+0x28)=window;X86_MEM32(st+0x2c)=end;
    X86_MEM32(st+0x30)=window;X86_MEM32(st+0x34)=window+offset;
    X86_MEM32(stream)=input;X86_MEM32(stream+4)=512;X86_MEM32(stream+8)=0;
    X86_MEM32(0x4fe718)=0;X86_MEM32(0x4fe71c)=1;
    X86_MEM32(table)=X86_MEM32(dist)=0x110;
    X86_MEM32(table+4)=len;X86_MEM32(dist+4)=distance;
    X86_MEM32(table+8)=0x160;
    std::memset(base+input,0,512);
    X86_MEM8(input+reps/4)=uint8_t(1u<<((reps%4)*2));
}
#define Check(ok) Require((ok), __LINE__)
void Require(bool ok,int line) { if(!ok){std::fprintf(stderr,"FAIL 236550 %d\n",line);std::abort();} }
double Measure(X86Func* fn,uint8_t* base,unsigned n,unsigned count) {
    X86Context c{};
    unsigned runs=500000/count;
    auto start=std::chrono::steady_clock::now();
    for(unsigned i=0;i<runs;++i){
        c.esp=stack;
        X86_MEM32(stack+4)=X86_MEM32(stack+8)=1;
        X86_MEM32(st+0x1c)=X86_MEM32(st+0x20)=0;
        X86_MEM32(st+0x34)=window+512;
        X86_MEM32(stream)=input;X86_MEM32(stream+4)=512;
        fn(c,base);
    }
    auto elapsed=std::chrono::steady_clock::now()-start;
    Check(X86_MEM32(st+0x34)==window+512+n*count);
    return std::chrono::duration<double,std::nano>(elapsed).count()/runs/count;
}
}
int main(int argc,char** argv) {
    auto *base=static_cast<uint8_t*>(VirtualAlloc(nullptr,2*bytes,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    Check(base!=nullptr);
    uint8_t* copy=base+bytes;
    for(unsigned i=0;i<bytes;++i)base[i]=uint8_t(i*61+(i>>4));
    unsigned cases=0;
    for(unsigned len:{3u,4u,7u,8u,15u,34u,128u,258u})
    for(unsigned distance:{1u,2u,3u,5u,16u,192u,2048u,32768u})
    for(unsigned offset:{0u,4u,223u,1280u,32510u})
    for(unsigned reps:{1u,5u,111u}){
        X86Context a{},b{};
        a.esp=stack;
        a.ebp=distance;a.edi=0x11223344;a.ebx=len;
        a.esi=offset;
        std::memcpy(&b,&a,sizeof(a));
        Setup(base,len,distance,offset,reps);
        std::memcpy(copy,base,bytes);
        Before(a,base);After(b,copy);
        Check(a.esp==stack+4);
        Check(X86_MEM32(st+0x34)>=window+offset+len);
        Check(!std::memcmp(&a,&b,sizeof(a)));
        Check(!std::memcmp(base,copy,bytes));
        ++cases;
    }
    // Also exercise literal, end-of-block and both invalid-code exits.
    for(unsigned mode:{0u,1u,2u,3u}){
        Setup(base,3,7,512,1);
        if(mode==0) { X86_MEM32(table)=0x100; X86_MEM32(table+4)=0x43; }
        if(mode==1) X86_MEM32(table)=0x160;
        if(mode==2) X86_MEM32(table)=0x140;
        if(mode==3) X86_MEM32(dist)=0x140;
        X86Context a{},b{};
        a.esp=stack;
        std::memcpy(&b,&a,sizeof(a));
        std::memcpy(copy,base,bytes);
        Before(a,base);After(b,copy);
        Check(a.esp==stack+4 && a.eax==(mode<2?1u:uint32_t(-3)));
        if(mode==0) Check(X86_MEM8(window+512)==0x43);
        Check(!std::memcmp(&a,&b,sizeof(a)));
        Check(!std::memcmp(base,copy,bytes));
        ++cases;
    }
    std::printf("PASS 236550 %u decoder exits, flags, stack and guest memory\n",cases);
    if(argc>1 && !std::strcmp(argv[1],"--bench")){
        for(unsigned len:{3u,4u,7u,12u,24u,128u,258u}){
            unsigned count=120;
            Setup(base,len,30,512,count);
            std::array<double,7> x{},y{};
            for(unsigned i=0;i<7;++i){
                if(i%2){x[i]=Measure(Before,base,len,count);y[i]=Measure(After,base,len,count);}
                else{y[i]=Measure(After,base,len,count);x[i]=Measure(Before,base,len,count);}
            }
            std::sort(x.begin(),x.end());std::sort(y.begin(),y.end());
            std::printf("%u %.2f %.2f\n",len,x[3],y[3]);
        }
    }
    VirtualFree(base,0,MEM_RELEASE);
}
