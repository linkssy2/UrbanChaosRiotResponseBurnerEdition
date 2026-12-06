"""Make source-rendered online footer commands clickable without replacing handlers."""
from pathlib import Path
import hashlib,re,struct

def prepare(area):
    area=Path(area);local=Path(__file__).parent
    image=(area/'assets/Default.xbe').read_bytes()
    base,=struct.unpack_from('<I',image,0x104);count,table=struct.unpack_from('<II',image,0x11c)
    sections=[struct.unpack_from('<6I',image,table-base+i*56) for i in range(count)]
    def read(address,size):
        s=next(s for s in sections if s[1]<=address and address+size<=s[1]+s[4])
        return image[s[3]+address-s[1]:s[3]+address-s[1]+size]
    for address,expected in ((0x2546B0,'83ec68'),(0x2548D8,'8b0d04975000'),(0x254996,'42')):
        assert read(address,len(bytes.fromhex(expected)))==bytes.fromhex(expected),hex(address)
    out=area/'src/common';(out/'xbe_online_menu_guest.inc').write_bytes((local/'xbe_online_menu_guest.inc').read_bytes())
    guest=out/'xbe_trial_guest_input.cpp';text=guest.read_text()
    if '#include "xbe_online_menu_guest.inc"' not in text:
        marker='#include "xbe_frontend_guest.inc"';assert text.count(marker)==1
        text=text.replace(marker,marker+'\n#include "xbe_online_menu_guest.inc"')
        marker='menu_pointer_begin(g_ecx);';assert text.count(marker)==1
        text=text.replace(marker,marker+'OnlineFooterBegin();')
        marker='case 9:result=';assert text.count(marker)==1
        text=text.replace(marker,marker+'OnlineFooterQuery()||')
        marker='    switch(op){';assert text.count(marker)==1
        text=text.replace(marker,marker+'\n    case 50:OnlineFooterEnter();break;\n    case 51:OnlineFooterBoundsBegin();break;\n    case 52:OnlineFooterBoundsEnd();break;')
    guest.write_text(text)
    path=area/'generated/game/x86_recomp.62.cpp';text=path.read_text()
    for address,operation in (('002546B0',50),('002548D8',51),('00254996',52)):
        marker='\t// '+address+' ';hook=f'\tTrialGuestHook(ctx, base, {operation});\n'
        assert text.count(marker)==1
        if hook+marker not in text:text=text.replace(marker,hook+marker)
    path.write_text(text)
    test=(local/'test_xbe_online_menu.cpp').read_text();host=(local/'xbe_trial_menu_input.cpp').read_text()
    start=host.index('bool TrialMenuFooterClick(');end=host.index('\n}',start)+2
    test=test.replace('// PRODUCTION_FOOTER_CLICK',host[start:end])
    (area/'src/compat/test_online_menu.cpp').write_text(test)

if __name__=='__main__':prepare(Path(__file__).resolve().parents[1]/'build/xbe-full-integration-20261014')
