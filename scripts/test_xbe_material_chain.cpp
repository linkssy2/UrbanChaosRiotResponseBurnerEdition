// The actual recompiled 90117 chain with its two external boundaries observed.
#include "cpu/x86_ops.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>

X86_EXTERN_FUNC(sub_0009011B);
X86_EXTERN_FUNC(sub_0009011F);
X86_EXTERN_FUNC(sub_0009012B);
X86_EXTERN_FUNC(sub_00090137);
X86_EXTERN_FUNC(sub_0009013F);

namespace {
constexpr uint32_t table=0x4eab70, sp=0x12000, material=0x14000;
uint8_t memory[0x500000];
struct Witness {
    X86Context call;
    uint32_t ret, argument, count;
};
Witness* witness=nullptr;
void Check(bool ok) {
    if(!ok){std::fprintf(stderr,"FAIL 90117 material chain\n");std::abort();}
}
}

extern "C" __declspec(noinline) void sub_0009C7A0(X86Context& ctx,uint8_t* base) {
    if(witness) {
        std::memcpy(&witness->call,&ctx,sizeof(ctx));
        witness->ret=X86_MEM32(ctx.esp);
        witness->argument=X86_MEM32(ctx.esp+4);
        ++witness->count;
    }
    ctx.eax=X86_MEM32(ctx.esp+4);
    ctx.ecx=0x491023u;
    ctx.zf^=1;
    ctx.cf^=1;
    ctx.esp+=4;
}
extern "C" __declspec(noinline) void sub_00090147(X86Context& ctx,uint8_t*) {
    if(witness) witness->count+=2;
    ctx.last_icall=0x90147;
}

/* CHAIN */

namespace {
uint32_t Compare() {
    auto* base=memory;
    for(unsigned i=0;i<32;++i) {
        X86_MEM32(table+i*4)=material+128+i*4;
        X86_MEM32(material+128+i*4)=0xabcd0000u+i;
    }
    unsigned n=0;
    for(unsigned bits=0;bits<32;++bits)
    for(unsigned cl=0;cl<256;++cl)
    for(unsigned dl:{0u,1u,127u,128u,255u}) {
        X86Context a{},b{};
        a.esp=sp+(cl&3);
        a.esi=material;
        a.eax=bits;
        a.ecx=0x45678900|cl;
        a.edx=0xffedcbaa;
        a.edi=bits*109;
        a.cf=bits&1;a.zf=(bits>>1)&1;a.sf=(bits>>2)&1;a.of=(bits>>3)&1;a.pf=(bits>>4)&1;
        X86_MEM8(a.esp+0x1a)=uint8_t(dl);
        X86_MEM8(material+0x2c)=uint8_t(cl^dl);
        std::memcpy(&b,&a,sizeof(a));
        Witness x{},y{};
        witness=&x;
        sub_00090117(a,base);
        uint8_t saved[8];
        std::memcpy(saved,base+b.esp-8,8);
        std::memset(base+b.esp-8,0xcc,8);
        witness=&y;
        After(b,base);
        witness=nullptr;
        Check(x.count==3 && y.count==3 && x.ret==0x9013c && x.ret==y.ret);
        Check(x.argument==(0xabcd0000u|bits|(cl?16:0)|(dl?8:0)) && x.argument==y.argument);
        Check(!std::memcmp(&x.call,&y.call,sizeof(a)));
        Check(!std::memcmp(&a,&b,sizeof(a)));
        Check(b.esp==sp+(cl&3) && b.zf==(cl==dl));
        Check(!std::memcmp(saved,base+b.esp-8,8));
        ++n;
    }
    return n;
}
double Time(X86Func* fn) {
    auto* base=memory;
    X86Context c{};
    c.esp=sp;c.esi=material;
    const auto start=std::chrono::steady_clock::now();
    for(unsigned i=0;i<500000;++i) {
        c.eax=i&7;c.ecx=(i>>3)&1;
        X86_MEM8(sp+0x1a)=(i>>4)&1;
        fn(c,base);
    }
    Check(c.esp==sp);
    return std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/500000;
}
}
int main(int argc,char** argv) {
    std::printf("PASS 90117 %u material call, flags, stack and return comparisons\n",Compare());
    if(argc==2 && !std::strcmp(argv[1],"--bench")){
        std::array<double,11> x{},y{};
        for(unsigned i=0;i<x.size();++i) {
            if(i%2){x[i]=Time(sub_00090117);y[i]=Time(After);}
            else{y[i]=Time(After);x[i]=Time(sub_00090117);}
        }
        std::sort(x.begin(),x.end());std::sort(y.begin(),y.end());
        std::printf("median ns/material before %.2f after %.2f\n",x[5],y[5]);
    }
}
