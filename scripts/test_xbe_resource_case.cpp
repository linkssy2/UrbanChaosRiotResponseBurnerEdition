// Compare both generated resolver prefixes at 22B319, before any cache mutation.
#include "cpu/x86_ops.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
constexpr uint32_t sp = 0x18000, input = 0x20000, tls = 0x9000;
constexpr uint32_t tablePtr = 0x504b88, mode = 0x504b90;
uint8_t original[0x510000], candidate[0x510000];
unsigned callbacks;
std::array<uint32_t, 7> flags;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL 22B280 line %d\n",__LINE__); std::abort(); } } while (0)
}

// Observe the original multibyte helper boundary, including a changing locale.
X86_FUNC(sub_002DB150) {
    CHECK(X86_MEM32(ctx.esp)==0x2D824Du && X86_MEM32(ctx.esp+8)==1);
    CHECK(X86_MEM32(ctx.esp+16)==0x22B2CCu && X86_MEM32(ctx.esp+20)==ctx.esi);
    CHECK(X86_MEM32(ctx.esp+4)==ctx.esi);
    ++callbacks;
    if (X86_MEM32(mode)==3) X86_MEM32(mode)=1;
    ctx.eax = ctx.esi & 1u;
    ctx.edx ^= ctx.esi;
    ctx.esp += 4;
}
/* CRT */

X86_FUNC(Before) {
/* Before */
    flags = {cf,zf,sf,of,pf,ca,cb};
}
X86_FUNC(After) {
/* After */
    flags = {cf,zf,sf,of,pf,ca,cb};
}

namespace {
void Setup(uint8_t* base, const std::string& key, uint32_t locale, uint32_t seed) {
    const uint32_t tab = 0x30000 + (seed & 1u) * 0x501;
    X86_MEM32(tablePtr)=tab;
    X86_MEM32(mode)=locale;
    // Both the low classification bit and the signed table index matter.
    for (int c=-128;c<128;++c) {
        const bool upper = (seed&2) ? !(c&1) : c>='A' && c<='Z';
        X86_MEM16(tab+2*c)=uint16_t(0xfffeu|unsigned(upper));
    }
    X86_MEM32(tls)=0x31415926;
    std::memset(base+sp-0x500,0xcd,0x520);
    X86_MEM32(sp+(seed&3)+4)=input;
    std::memcpy(base+input,key.c_str(),key.size()+1);
}
void Compare(const std::string& key, uint32_t locale, uint32_t seed) {
    X86Context a{},b{};
    a.esp=sp+(seed&3); a.fs_base=tls;
    a.ecx=0x11223344; a.esi=0xfedcba98; a.edx=0xabcdefff;
    a.ebp=0x5588; a.ebx=0x12345678; a.edi=seed;
    a.cf=seed&1; a.zf=seed>>1&1; a.of=seed>>2&1; a.sf=seed>>3&1; a.pf=seed>>4&1;
    a.df=seed&1;
    std::memcpy(&b,&a,sizeof(a));
    Setup(original,key,locale,seed);
    Setup(candidate,key,locale,seed);
    callbacks=0;
    Before(a,original);
    const auto expected=flags;
    const auto calls=callbacks;
    callbacks=0;
    After(b,candidate);
    const auto characters=std::count_if(key.begin(),key.end(),[](char c){return c!='/' && c!='\\';});
    CHECK(calls==(int32_t(locale)<=1 ? 0u : locale==3 ? unsigned(characters!=0) : unsigned(characters)));
    CHECK(calls==callbacks && expected==flags);
    CHECK(!std::memcmp(&a,&b,sizeof(a)));
    CHECK(!std::memcmp(original+sp-0x500,candidate+sp-0x500,0x520));
    CHECK(!std::memcmp(original+tls,candidate+tls,4));
    CHECK(!std::memcmp(original+mode,candidate+mode,4));
    CHECK(a.esp==sp+(seed&3)-0x468 && a.eax<=key.size());
    CHECK(a.eax==std::strlen(reinterpret_cast<char*>(original+a.esp+0x5c)));
}
double Measure(X86Func* fn) {
    constexpr unsigned count=40000;
    X86Context ctx{};
    ctx.fs_base=tls;
    const auto start=std::chrono::steady_clock::now();
    for (unsigned i=0;i<count;++i) {
        ctx.esp=sp;
        fn(ctx,original);
    }
    const auto elapsed=std::chrono::steady_clock::now()-start;
    return std::chrono::duration<double,std::nano>(elapsed).count()/count;
}
}

int main(int argc,char** argv) {
    unsigned n=0;
    for (uint32_t locale : {0u,1u,2u,3u,0x80000000u}) {
        for (const char* key : {"","/","///\\","GUI//Icon\\A.TGA=NoMipMap","a\\\\//B.C#option/"})
            Compare(key,locale,n++);
        for (unsigned len : {1u,15u,16u,45u,128u,1023u})
            Compare(std::string(len,'Z'),locale,n++);
        for (unsigned c=1;c<256;++c) {
            std::string key="A//b\\";
            key+=char(c);
            key+=".TGA";
            Compare(key,locale,c);
            Compare(key,locale,c^2u);
            n+=2;
        }
    }
    CHECK(!std::memcmp(original,candidate,sizeof(original)));
    std::printf("PASS 22B280 %u normalized keys, guest state, stack and multibyte dispatch\n",n);
    if (argc>1 && !std::strcmp(argv[1],"--bench")) {
        Setup(original,"Scene/Canals//Building/ConcretePanel01.TGA=NoMipMap",1,0);
        std::array<double,7> before{},after{};
        for (unsigned i=0;i<7;++i) {
            if (i&1) { before[i]=Measure(Before); after[i]=Measure(After); }
            else { after[i]=Measure(After); before[i]=Measure(Before); }
        }
        std::sort(before.begin(),before.end()); std::sort(after.begin(),after.end());
        std::printf("22B280 prefix ns/key before %.2f after %.2f\n",before[3],after[3]);
    }
}
