"""One-use approved-account Select at the pinned retail account menu only."""
from pathlib import Path
import hashlib
import struct
import shutil

def prepare(area):
    area=Path(area);local=Path(__file__).parent
    image=(area/'assets/Default.xbe').read_bytes()
    base,=struct.unpack_from('<I',image,0x104);count,table=struct.unpack_from('<II',image,0x11c)
    sections=[struct.unpack_from('<6I',image,table-base+i*56) for i in range(count)]
    section=next(s for s in sections if s[1]<=0x27D2F0 and 0x27D9F0<=s[1]+s[4])
    start=section[3]+0x27D2F0-section[1]
    assert hashlib.sha256(image[start:start+0x700]).hexdigest()=='5de1066b4bba31a235226aa6267c00c73e5da3070a6d51d864cd8912b48330e6'
    path=area/'generated/game/x86_recomp.66.cpp';source=path.read_text()
    include='#include "kernel/memory.h"\n#include "xbe_input_memory.h"\n#include "xbe_online_resume.h"\n'
    accept='\tif(trial_online::RestartAccount().Accept(base,ctx.esi,ctx.ebp,TrialGuestReadable))ctx.eax=(ctx.eax&0xffffff00u)|1u;\n'
    source=source.replace(include,'').replace('#include "xbe_online_resume.h"\n','')
    source='\n'.join(line for line in source.split('\n') if 'trial_online::RestartAccount().' not in line)
    call='\tX86_PUSH32(0x27D8FBu); sub_002745F0(ctx, base);\n'
    assert source.count(call)==1
    source=include+source.replace(call,call+accept)
    path.write_text(source)
    shutil.copy2(local/'xbe_online_resume.h',area/'src/common/xbe_online_resume.h')
