"""Implement the original guest modular-exponentiation export; no key material."""
from pathlib import Path
import random

EXPORT = '''KERNEL_EXPORT(345, XcModExp, 5) {
    if(!a[4]||a[4]>trial_modexp::MaxWords)return 0;
    const uint32_t bytes=a[4]*4;
    void* output=DesBuffer(a[0],bytes);
    const void* input=DesBuffer(a[1],bytes);
    const void* exponent=DesBuffer(a[2],bytes);
    const void* modulus=DesBuffer(a[3],bytes);
    return trial_modexp::Calculate(output,input,exponent,modulus,a[4])?1:0;
}'''


def patch(source):
    old='KERNEL_EXPORT(345, XcModExp, 5) { return 0; }'
    if source.count(old)!=1:raise ValueError('Unqualified modular exponentiation stub')
    return '#include "xbe_online_modexp.h"\n'+source.replace(old,EXPORT)


def fixture(source):
    begin=source.index('static void* DesBuffer(')
    end=source.index('KERNEL_EXPORT(346',begin)
    result='''#undef NDEBUG
#include "xbe_online_modexp.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>
std::array<uint8_t,4096> ram{};
namespace mem {bool IsCommitted(uint32_t p){return p<4096;}}
void* HostPtr(uint32_t p){assert(p<ram.size());return ram.data()+p;}
#define KERNEL_EXPORT(ord,name,count) uint32_t name(std::array<uint32_t,count> a)
'''+source[begin:end]+EXPORT+'\nint main(){\n'
    rng=random.Random(345)
    cases=[(1,4,13,497),(2,0,0,1),(2,0,0,17),(3,2**95+9,17,7)]
    for words in (1,2,3,24,24,32):
        cases.append((words,rng.getrandbits(words*32),rng.getrandbits(words*32),rng.getrandbits(words*32)|1))
    def array(value,words):return '{'+','.join(f'0x{(value>>(32*i))&0xffffffff:08x}u' for i in range(words))+'}'
    for n,b,c,d in cases:
        result+=f'''{{
 const uint32_t b[]={array(b,n)},c[]={array(c,n)},d[]={array(d,n)},expected[]={array(pow(b,c,d),n)};
 ram.fill(0xa5);std::memcpy(HostPtr(512),b,sizeof b);std::memcpy(HostPtr(1024),c,sizeof c);std::memcpy(HostPtr(1536),d,sizeof d);
 assert(XcModExp({{2048,512,1024,1536,{n}}})==1);
 assert(!std::memcmp(HostPtr(2048),expected,sizeof expected)&&ram[2047]==0xa5&&ram[2048+sizeof expected]==0xa5);
 assert(XcModExp({{512,512,1024,1536,{n}}})==1&&!std::memcmp(HostPtr(512),expected,sizeof expected));
}}
'''
    result+='''
ram.fill(0xa5);std::memset(HostPtr(1536),0,4);auto before=ram;
assert(!XcModExp({2048,512,1024,1536,1})&&ram==before);
assert(!XcModExp({2048,512,1024,1536,0})&&ram==before);
assert(!XcModExp({2048,512,1024,1536,129})&&ram==before);
bool rejected=false;try{XcModExp({2048,4094,1024,1536,1});}catch(const std::invalid_argument&){rejected=true;}
assert(rejected&&ram==before);
std::puts("PASS XcModExp export: independent Python pow vectors through 1024 bits, 768-bit exchange, aliasing, bounds, zero modulus and exponent");
}
'''
    return result


def prepare(area):
    area=Path(area);p=area/'src/compat/xboxkrnl.cpp';s=patch(p.read_text());p.write_text(s)
    (area/'src/common/xbe_online_modexp.h').write_bytes(Path(__file__).with_name('xbe_online_modexp.h').read_bytes())
    (area/'src/compat/test_online_modexp.cpp').write_text(fixture(s))
