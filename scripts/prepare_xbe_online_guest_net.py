"""Use the title's original network stack through its debug Ethernet ABI.

Opt-in requires a selected console profile and assigned virtual IP. Offline and
existing System Link HLE remain the default. No account or image is generated here.
"""
from pathlib import Path
import re

WRAPPER=r'''
// Native Live must share the original XNet object across every guest socket API.
#undef HLE_STDCALL
#define HLE_STDCALL(name, nargs) \
    X86_EXTERN_FUNC(GUEST_ORIG(name)); \
    HLE_ABI_(hle_abi_##name, hle_args_##name, #name, ::hle::Map{}, \
        !hle_abi_##name::map.mapped || hle_abi_##name::map.n == (nargs)) \
    static uint32_t hle_##name(X86Context& ctx,const hle_args_##name& a); \
    X86_FUNC(GUEST(name)) { \
        if constexpr(HAS_##name) { \
            if(trial_guest_net::Enabled()) { \
                trial_guest_net::BindCurrentThread(); \
                GUEST_ORIG(name)(ctx,base);return; \
            } \
        } \
        const uint32_t result=hle_##name(ctx,hle_args_##name{ctx}); \
        kernel::Return(ctx,result,hle_abi_##name::map.mapped?hle_abi_##name::map.pops:(nargs)); \
    } \
    static uint32_t hle_##name([[maybe_unused]] X86Context& ctx,[[maybe_unused]] const hle_args_##name& a)
'''


def prepare(area,sdk):
    area=Path(area);path=area/'src/compat/xnet.cpp';source=path.read_text()
    marker='#include "xbe_xnet_address.h"'
    if source.count(marker)!=1 or 'Native Live must share' in source:raise ValueError('Unqualified XNet bridge source')
    source=source.replace(marker,marker+'\n#include "xbe_online_guest_net.h"\n'+WRAPPER)
    path.write_text(source)
    path=area/'src/compat/xboxkrnl.cpp';source=path.read_text()
    marker='KERNEL_EXPORT(252, PhyGetLinkState, 1) { return 0; }'
    if source.count(marker)!=1:raise ValueError('Unqualified PHY source')
    source='#include "xbe_online_guest_net.h"\n'+source.replace(marker,'KERNEL_EXPORT(252, PhyGetLinkState, 1) { return trial_guest_net::LinkState(); }')
    path.write_text(source)
    for name in ('xbe_online_guest_net.h','xbe_online_guest_net.cpp','xbe_online_ethernet.h','xbe_online_peer_route.h','xbe_online_nat.h','xbe_online_nat_wire.h','xbe_online_nat_crypto.h','xbe_online_net_diagnostics.h'):
        (area/'src/common'/name).write_bytes(Path(__file__).with_name(name).read_bytes())
    fixture(area,sdk)


def fixture(area,sdk):
    area,sdk=Path(area),Path(sdk)
    guest=(area/'generated/game/x86_recomp.119.cpp').read_text()
    addresses=('003E16F9','003E0FE1','003E1273','003E1633','003E1644')
    bodies=[]
    for address in addresses:
        start=guest.index('X86_FUNC(__imp__sub_'+address+')')
        bodies.append(guest[start:guest.index('X86_WEAK_FUNC(sub_'+address,start)])
    code='\n'.join(bodies)
    # This is an import relocation, not a different guest instruction or ABI.
    marker='{ uint32_t ea = (uint32_t)(0x44B36Cu); ctx.edi = (uint32_t)(X86_MEM32(ea)); }'
    if code.count(marker)!=1:raise ValueError('Guest shutdown import changed')
    code=code.replace(marker,'ctx.edi=0xfe000000u+47u*4u;')
    known={'003D9F92','003D2112','003D9DBA','003D9B01','003DE6C7'}
    called=set(re.findall(r'\bsub_([0-9A-F]{8})\(ctx, base\)',code))
    unused='\n'.join('X86_FUNC(sub_'+a+'){std::abort();}' for a in sorted(called-known))
    dispatch=(sdk/'runtime/cpu/dispatch.cpp').read_text()
    start=dispatch.index('uint32_t CallGuest(X86Context& ctx, uint32_t fn, const uint32_t* args, size_t count) {')
    call=dispatch[start:dispatch.index('\n}  // namespace kernel',start)]
    call=call.replace('    x86_icall(ctx, g_base, fn);','    x86_icall(ctx, g_base, fn);\n    assert(ctx.esp==esp); // Verify guest cleanup before the host restores ESP.')
    template=Path(__file__).with_name('test_xbe_online_guest_net.cpp').read_text()
    template=template.replace('// EMITTED_CALL_GUEST',call).replace('// UNREACHED_GUEST_FUNCTIONS',unused).replace('// EMITTED_GUEST_FUNCTIONS',code)
    (area/'src/compat/test_online_guest_net.cpp').write_text(template)
