"""Mask retail cheat effect reads without changing saved profile bytes."""
from pathlib import Path
import hashlib
import json
import re

INCLUDE = '#include "xbe_cheat_policy.h"\n'
READ = 'trial_cheat_policy::Read(base,ea)'
AMMO = 'trial_cheat_policy::Read(base,0x515437u)'


def clean(text):
    return text.replace(INCLUDE, '').replace(READ, 'X86_MEM8(ea)').replace(AMMO, 'X86_MEM8(0x515437u)')


def transform(text):
    lines = text.splitlines(keepends=True)
    evidence = []
    for index, line in enumerate(lines):
        # Include computed table-index reads, but never stores. The runtime
        # checks the exact profile address before masking unrelated fields.
        if (re.search(r'\+ 0x(?:17[9A-F]|18[0-7])u\)', line)
                and 'X86_MEM8(ea)' in line and 'X86_MEM8(ea) =' not in line):
            evidence.append(lines[index-1] + line)
            lines[index] = line.replace('X86_MEM8(ea)', READ)
        elif 'X86_MEM8(0x515437u)' in line:
            evidence.append(line)
            lines[index] = line.replace('X86_MEM8(0x515437u)', AMMO)
    result = ''.join(lines)
    if evidence:
        result = INCLUDE + result
    assert clean(result) == text
    return result, evidence


def unprepare(area):
    for path in (Path(area)/'generated/game').glob('x86_recomp.*.cpp'):
        text=path.read_text();original=clean(text)
        if original!=text:path.write_text(original)


def prepare(area):
    area=Path(area);local=Path(__file__).parent
    pins=json.loads((local/'xbe_cheat_policy_pins.json').read_text())
    observed={};changes=[]
    for path in sorted((area/'generated/game').glob('x86_recomp.*.cpp')):
        text=clean(path.read_text());result,sites=transform(text)
        if sites:
            observed[path.name]={'count':len(sites),'sha256':hashlib.sha256(''.join(sites).encode()).hexdigest()}
            changes.append((path,result))
    assert observed==pins, 'Retail cheat-read sites changed; audit before updating pins'
    for path,result in changes:path.write_text(result)
    (area/'src/common/xbe_cheat_policy.h').write_text((local/'xbe_cheat_policy.h').read_text())
    # Execute the identical masked production reload/throw code in the fixture.
    path=area/'src/compat/test_cheats.cpp'
    text=path.read_text();result,_=transform(text)
    path.write_text(result)
