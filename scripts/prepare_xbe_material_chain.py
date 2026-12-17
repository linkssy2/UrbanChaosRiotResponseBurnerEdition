"""Fold five fallthroughs inside the pinned 8FF30 material path."""
import hashlib
from pathlib import Path
import re


SHA = '36b19d951126969a7fe1a89c25f757b26539a67252966cfc3089999c918f3b1e'
NEXT = ('1B', '1F', '2B', '37', '3F')
TAIL = '\t{ X86_SAVE_FLAGS(); sub_0009011B(ctx, base); return; }'
MARK = '\t// UC_MATERIAL_FALLTHROUGH\n'


def prepare(area):
    area = Path(area)
    path = area/'generated/game/x86_recomp.14.cpp'
    source = path.read_text()
    begin = source.index('X86_FUNC(__imp__sub_00090117)')
    end = source.index('X86_FUNC(__imp__sub_00090147)', begin)
    current = source[begin:end]
    original = current
    if MARK in current:
        original = current[:current.index(MARK)] + TAIL + current[current.index('\n}'):]
    assert hashlib.sha256(original.encode()).hexdigest() == SHA, '90117 material chain drift'
    # The five tail calls must still be plain generated wrappers. Keep every
    # individual guest entry available to dispatch and independent callers.
    addresses = re.compile(rb'000901(?:1B|1F|2B|37|3F)\b', re.I)
    assert not addresses.search(path.with_name('image_symbols.h').read_bytes())
    for p in (area/'src').rglob('*'):
        if p.suffix in ('.cpp', '.h', '.inc', '.c') and not p.name.startswith('test_'):
            assert not addresses.search(p.read_bytes()), f'material override in {p}'
    # No condition depends on ca/cb across these entries. Keep flag publication
    # even at the 9C7A0 guest call, including its original stack and return PC.
    merged = MARK
    for suffix in NEXT:
        i = original.index('X86_FUNC(__imp__sub_000901' + suffix + ')')
        i = original.index('\t// ', i)
        code = original[i:original.index('\n}', i)]
        merged += '\tX86_SAVE_FLAGS();\n\tca = cb = 0;\n'
        merged += code if suffix == NEXT[-1] else code[:code.index('\t{ X86_SAVE_FLAGS();')]
    assert original.count(TAIL) == 1
    changed = original.replace(TAIL, merged)
    assert current in (original, changed)
    after = changed[:changed.index('\n}') + 2].replace('__imp__sub_00090117', 'After')
    fixture = Path(__file__).with_name('test_xbe_material_chain.cpp').read_text()
    assert fixture.count('/* CHAIN */') == 1
    (area/'src/compat/test_material_chain.cpp').write_text(fixture.replace('/* CHAIN */', original + after))
    path.write_text(source[:begin] + changed + source[end:])
