"""Qualify the retail multiplayer picker and retain its original callbacks."""
from pathlib import Path
import hashlib
import re
import struct


def prepare(area):
    area=Path(area);local=Path(__file__).parent
    image=(area/'assets/Default.xbe').read_bytes()
    base=struct.unpack_from('<I',image,0x104)[0]
    count,table=struct.unpack_from('<II',image,0x11c)
    sections=[struct.unpack_from('<6I',image,table-base+i*56) for i in range(count)]
    for address,size,digest in [
        (0x259860,0x1b2,'0d0b292be1ce826ec87e26d4cb0aa54fa99c8f2f3d991e55ea93efa5c5088f4d'),
        (0x2756b0,1256,'9a35034a730d5da36f43f2d39624ec19f7ff8817a95b66271865814dae1975a9'),
        (0x275560,193,'cc98c37310221dc405605de31cdf7942edf355db18f57eee194bfa73613b9068'),
        (0x501268,216,'d9460439168adb6be34725546d007b128b3ed989bd405f135fc658b3ede33523'),
        (0x4ff104,36,'fbde4fcd32aa7087d6d66b68eeddf969309c4a473236fd18afbf38941a1bf286')]:
        section=next(s for s in sections if s[1]<=address and address+size<=s[1]+s[4])
        offset=section[3]+address-section[1]
        assert hashlib.sha256(image[offset:offset+size]).hexdigest()==digest,hex(address)
    (area/'src/common/xbe_multiplayer_menu_guest.inc').write_bytes((local/'xbe_multiplayer_menu_guest.inc').read_bytes())
    path=area/'generated/game/x86_recomp.65.cpp';text=path.read_text()
    match=re.search(r'X86_FUNC\(__imp__sub_002756B0\) \{.*?^\}',text,re.S|re.M)
    assert match
    old=body=match[0]
    enter='\tTrialGuestHook(ctx, base, 42);\n'
    if enter not in body:body=body.replace('{\n','{\n'+enter,1)
    leave='\tTrialGuestHook(ctx, base, 43);\n'
    if leave not in body:body=body.replace('\tctx.esp += 12; return;',leave+'\tctx.esp += 12; return;')
    marker='\t// 00275707 push 0x20'
    insertion='''\tif (TrialGuestHook(ctx, base, 44)) {
        const auto saved = ctx;
        ctx.ecx = ctx.esi;
        X86_PUSH32(0x275707u); sub_00275160(ctx, base);
        ctx = saved;
    }
'''
    if insertion not in body:
        assert body.count(marker)==1;body=body.replace(marker,insertion+marker,1)
    assert body.count(leave)==3
    text=text.replace(old,body,1);path.write_text(text)
    path=area/'generated/game/x86_recomp.62.cpp';text=path.read_text()
    marker='X86_FUNC(__imp__sub_00259860) {\n'
    insertion='\tif (TrialGuestHook(ctx, base, 45)) { ctx.esp += 4; return; }\n'
    if insertion not in text:
        assert text.count(marker)==1;text=text.replace(marker,marker+insertion,1)
    path.write_text(text)
    arrow=re.search(r'X86_FUNC\(__imp__sub_00259860\) \{.*?^\}',text,re.S|re.M)
    assert arrow and '// 00259A11 ret\n\tctx.esp += 4; return;' in arrow[0]
    fixture=area/'src/compat/test_frontend.cpp';test=fixture.read_text()
    marker='// ORIGINAL_MULTIPLAYER_ARROW_PATH'
    if marker in test:
        assert test.count(marker)==1
        fixture.write_text(test.replace(marker,arrow[0]))
