#undef NDEBUG
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include "gpu/vertex.h"
/* UV_INCLUDES */
namespace gpu {
/* UV_BASE */
/* UV_CURRENT */
}
using namespace gpu;

static volatile unsigned sink;
__declspec(noinline) static double Time(bool (*fn)(const State&,const Assembled&),State& s,Assembled& a) {
    unsigned n=std::max(1000u,1000000u/a.vertex_count),sum=0;
    auto t=std::chrono::steady_clock::now();
    for(unsigned i=0;i<n;++i)sum+=fn(s,a);
    sink=sum;
    return std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-t).count()/n;
}
int main(int argc,char** argv) {
    State s;
    Assembled a;
    a.regs=0x207;
    a.elements[9]={DXGI_FORMAT_R32G32_FLOAT,0,0};
    a.vertex_count=1;
    auto* mem=static_cast<uint8_t*>(VirtualAlloc(nullptr,8192,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    DWORD old;
    assert(mem&&VirtualProtect(mem+4096,4096,PAGE_NOACCESS,&old));
    unsigned tests=0;
    auto check=[&] {assert(Baseline(s,a)==UnitTexcoords(s,a));++tests;};
    a.buffers[0]={mem+4096,8,8};
    check();
    s.tss[3][kTssAddressV]=kTaddressWrap;
    a.buffers[0]={mem+4088,8,8};
    check();assert(UnitTexcoords(s,a));
    a.buffers[0].bytes=7;check();
    a.buffers[0].bytes=8;a.elements[9].offset=1;
    assert(!UnitTexcoords(s,a));
    a.elements[9].offset=0;
    a.vertex_count=2;a.buffers[0].bytes=16;
    float fail=2;std::memcpy(mem+4088,&fail,4);check();
    assert(VirtualFree(mem,0,MEM_RELEASE));
    std::vector<uint8_t> v(4097*32+1);
    a.elements[9].offset=24;
    a.buffers[0]={v.data()+1,4097*32,32};
    for(unsigned count:{0u,1u,2u,3u,7u,32u,127u,4096u,4097u}) {
        a.vertex_count=count;
        check();
        if(!count)continue;
        for(auto j:{0u,count/2,count-1})for(unsigned axis:{0u,4u}) {
            auto* p=v.data()+1+32*j+24+axis;
            for(float x:{0.f,-0.f,-1e-4f,std::nextafter(-1e-4f,-1.f),1.0001f,std::nextafter(1.0001f,2.f),
                         std::numeric_limits<float>::quiet_NaN(),INFINITY,-INFINITY}) {
                std::memcpy(p,&x,4);check();
            }
            std::memset(p,0,4);
        }
    }
    a.vertex_count=3;
    a.regs|=1u<<15;
    a.elements[15]={DXGI_FORMAT_R32G32_FLOAT,0,3};check();
    std::memcpy(v.data()+4,&fail,4);check();assert(!UnitTexcoords(s,a));
    a.repacked=true;check();a.repacked=false;
    a.vertices.push_back(0);check();a.vertices.clear();
    std::printf("PASS %u UV results and guarded float2 reads\n",tests);
    if(argc==2&&!std::strcmp(argv[1],"--bench")) {
        a.regs=0x207;
        for(unsigned count:{1u,3u,4u,12u,64u,128u,512u,4096u})for(float first:{0.f,2.f}) {
            a.vertex_count=count;std::memcpy(v.data()+25,&first,4);
            std::array<double,7> x,y;
            for(int i=0;i<7;++i){
                if(i%2){x[i]=Time(Baseline,s,a);y[i]=Time(UnitTexcoords,s,a);}
                else {y[i]=Time(UnitTexcoords,s,a);x[i]=Time(Baseline,s,a);}
            }
            std::sort(x.begin(),x.end());std::sort(y.begin(),y.end());
            std::printf("%u %s median ns/scan %.3f %.3f\n",count,first?"reject":"pass",x[3],y[3]);
        }
    }
}
