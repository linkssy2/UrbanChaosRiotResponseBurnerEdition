"""Preserve the retail empty XNADDR registration without routing a fake peer."""
from pathlib import Path


def patch(source):
    replacements = [
        ('#include "xdk/hle.h"', '#include "xdk/hle.h"\n#include "xbe_xnet_address.h"'),
        ('    uint32_t ina = R32(a[0]);\n    if (!ina) return WSAEINVAL;',
         '    uint32_t ina = trial_xnet::Address(static_cast<const uint8_t*>(HostPtr(a[0])));\n    if (!ina) return WSAEINVAL;'),
        ('int SendOnce(SOCKET s, const uint8_t* data, int len, const sockaddr_in* to) {',
         'int SendOnce(SOCKET s, const uint8_t* data, int len, const sockaddr_in* to) {\n'
         '    if (to && !trial_xnet::Routable(to->sin_addr.s_addr)) { WSASetLastError(WSAEHOSTUNREACH); return SOCKET_ERROR; }'),
        ('    sockaddr_in to = GuestAddr(a[1]);',
         '    sockaddr_in to = GuestAddr(a[1]);\n    if (!trial_xnet::Routable(to.sin_addr.s_addr)) return Fail(WSAEHOSTUNREACH);'),
        ('    g_pending.clear();', '    g_pending.clear();\n    g_peers.erase(trial_xnet::kUnresolvedAddress);'),
    ]
    for old, new in replacements:
        if source.count(old) != 1:
            raise ValueError('XNet source contract changed: ' + old)
        source = source.replace(old, new)
    return source


def prepare(area, sdk):
    area, sdk = Path(area), Path(sdk)
    source = patch((sdk/'runtime/xdk/xnet.cpp').read_text())
    (area/'src/compat/xnet.cpp').write_text(source)
    (area/'src/compat/test_xnet_registration.cpp').write_text(fixture(source))
    (area/'src/common/xbe_xnet_address.h').write_bytes(Path(__file__).with_name('xbe_xnet_address.h').read_bytes())


def fixture(source):
    functions = []
    for name in ('XNetXnAddrToInAddr', 'XNetInAddrToXnAddr'):
        begin = source.index('HLE_STDCALL(' + name + ',')
        functions.append(source[begin:source.index('\n}', begin)+2])
    return r'''
#undef NDEBUG
#include "xbe_xnet_address.h"
#include <array>
#include <atomic>
#include <cassert>
#include <mutex>
#include <unordered_map>
#include <cstdio>
constexpr int WSAEINVAL=10022;
constexpr uint32_t kXnAddrSize=36;
std::array<uint8_t,4096> ram{};
void* HostPtr(uint32_t p){assert(p<ram.size());return ram.data()+p;}
uint32_t R32(uint32_t p){uint32_t v;std::memcpy(&v,HostPtr(p),4);return v;}
void W32(uint32_t p,uint32_t v){std::memcpy(HostPtr(p),&v,4);}
std::mutex g_lock;
uint32_t g_local=0x0100007f;
int g_instance=1;
std::atomic<uint32_t> g_remote{0};
std::array<uint8_t,8> g_kid{};
std::unordered_map<uint32_t,std::array<uint8_t,36>> g_peers;
bool Private(uint32_t){return true;}
uint32_t JoinAddress(){return 0;}
void OwnXnAddr(uint8_t* p){std::memset(p,0,36);std::memcpy(p,&g_local,4);}
#define HLE_STDCALL(name,n) uint32_t name(std::array<uint32_t,n> a)
''' + '\n'.join(functions) + r'''
int main(){
    constexpr uint32_t xn=64,key=128,out=192,back=256;
    assert(XNetXnAddrToInAddr({xn,key,out})==0);
    const uint32_t opaque=R32(out);
    assert(opaque==trial_xnet::kUnresolvedAddress&&!trial_xnet::Routable(opaque));
    assert(XNetInAddrToXnAddr({opaque,back,0})==0);
    assert(std::memcmp(HostPtr(xn),HostPtr(back),36)==0);
    W32(xn,0x0200007f);
    assert(XNetXnAddrToInAddr({xn,key,out})==0&&R32(out)==0x0200007f);
    assert(XNetInAddrToXnAddr({R32(out),back,0})==0);
    assert(std::memcmp(HostPtr(xn),HostPtr(back),36)==0);
    std::memset(HostPtr(xn),0,36);ram[xn+10]=1;W32(out,0xdeadbeef);
    assert(XNetXnAddrToInAddr({xn,key,out})==WSAEINVAL&&R32(out)==0xdeadbeef);
    assert(g_peers.size()==2);
    std::puts("PASS emitted XNet registration, reverse lookup, real peer preservation, invalid input");
}
'''
