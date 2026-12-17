"""Mask retail cheat effect reads without changing saved profile bytes."""
from pathlib import Path
import hashlib
import json
import re

INCLUDE = '#include "xbe_cheat_policy.h"\n'
READ = 'trial_cheat_policy::Read(base,ea)'
CAMPAIGN = 'trial_cheat_policy::CampaignRead(base,ea)'
# Profile getter followed by the campaign level / Terror menu check.
CAMPAIGN_SITES = frozenset('002607D2 00260837 00260FDB 00261157 0026EDA7 0026EF9E 0026F05B 0026FD87 00270803 00271570 00271615 00271628 00276CB3'.split())
AMMO = 'trial_cheat_policy::Read(base,0x515437u)'


def clean(text):
    return text.replace(INCLUDE, '').replace(CAMPAIGN, 'X86_MEM8(ea)').replace(READ, 'X86_MEM8(ea)').replace(AMMO, 'X86_MEM8(0x515437u)')


def transform(text):
    lines = text.splitlines(keepends=True)
    evidence = []
    for index, line in enumerate(lines):
        # Include computed table-index reads, but never stores. The runtime
        # checks the exact profile address before masking unrelated fields.
        if (re.search(r'\+ 0x(?:17[9A-F]|18[0-7])u\)', line)
                and 'X86_MEM8(ea)' in line and 'X86_MEM8(ea) =' not in line):
            evidence.append(lines[index-1] + line)
            pc = lines[index-1].strip().split()[1]
            target = CAMPAIGN if pc in CAMPAIGN_SITES else READ
            if target == CAMPAIGN:
                assert '0x17Bu' in line or '0x17Fu' in line
            lines[index] = line.replace('X86_MEM8(ea)', target)
        elif 'X86_MEM8(0x515437u)' in line:
            evidence.append(line)
            lines[index] = line.replace('X86_MEM8(0x515437u)', AMMO)
    result = ''.join(lines)
    if evidence:
        result = INCLUDE + result
    assert clean(result) == text
    return result, evidence


def campaign_fixture(text, game):
    unit = (game/'x86_recomp.65.cpp').read_text()
    # Compile the entire shipped level-list path and its three profile helpers.
    bodies=[]
    for number,pc in ((8,'00058C30'),(9,'00063BF0'),(9,'00063CD0'),(65,'0026EF70')):
        source=(game/f'x86_recomp.{number}.cpp').read_text()
        start=source.index('X86_FUNC(__imp__sub_'+pc+')')
        body=source[start:source.index('X86_WEAK_FUNC',start)]
        bodies.append(body.replace('__imp__sub_', 'sub_', 1))
    assert text.count('// CAMPAIGN_LIST')==1
    text=text.replace('// CAMPAIGN_LIST','\n'.join(bodies))
    # Execute the production profile reads for campaign and difficulty selection.
    lines = unit.splitlines()
    for pc in ('0026EF9E', '0026F05B', '00271615', '00271628'):
        (body,) = [lines[i+1] for i,line in enumerate(lines) if line.strip().startswith('// '+pc+' ')]
        marker = '// CAMPAIGN_READ_'+pc
        assert text.count(marker)==1
        text = text.replace(marker,body.strip())
    return text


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
    assert sum(result.count(CAMPAIGN) for _,result in changes)==15
    assert observed==pins, 'Retail cheat-read sites changed; audit before updating pins'
    for path,result in changes:path.write_text(result)
    (area/'src/common/xbe_cheat_policy.h').write_text((local/'xbe_cheat_policy.h').read_text())
    # Execute the identical masked production reload/throw code in the fixture.
    path=area/'src/compat/test_cheats.cpp'
    text=path.read_text();result,_=transform(text)
    path.write_text(campaign_fixture(result,area/'generated/game'))
