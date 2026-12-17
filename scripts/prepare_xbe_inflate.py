"""Keep the archive decoder registers local inside its no-call fast loop."""
import hashlib
from pathlib import Path
import re

NAME = '__imp__sub_00236550'
SHA = '9f620a2f313b06fd86b541804a102dc13e31b171e8913390ed1ca29eade25cae'


def transform(original):
    # This leaf has no calls. Keep the integer registers local across backedges,
    # retaining each x86 memory access, stack operation, barrier and return.
    assert hashlib.sha256(original.encode()).hexdigest() == SHA, '236550 guest ABI drift'
    i = original.index('// 0023656A')
    head, code = original[:i], original[i:]
    assert 'X86_PUSH32' not in code and code.count('return;') == 3
    registers = ('eax', 'ebx', 'ecx', 'edx', 'edi', 'esi', 'ebp')
    head += '// UC_INFLATE_REGISTERS\n'
    for reg in registers:
        head += f'\tuint32_t {reg} = ctx.{reg};\n'
        code = code.replace('ctx.'+reg, reg)
    commit = ' '.join(f'ctx.{r} = {r};' for r in registers)
    return head + '\t' + code.replace('return;', commit + ' return;')


def body(text, name):
    matches = re.findall(r'^X86_FUNC\(' + name + r'\) \{.*?^\}', text, re.M | re.S)
    assert len(matches) == 1, name
    return matches[0]


def prepare(area):
    area = Path(area)
    path = area/'generated/game/x86_recomp.58.cpp'
    test = area/'src/compat/test_inflate.cpp'
    source = path.read_text()
    current = body(source, NAME)
    original = current
    if 'UC_INFLATE_REGISTERS' in current:
        original = body(test.read_text(), 'Before').replace('X86_FUNC(Before)', 'X86_FUNC(' + NAME + ')')
    changed = transform(original)
    assert current in (original, changed)
    fixture = Path(__file__).with_name('test_xbe_inflate.cpp').read_text()
    for label, code in [('Before', original), ('After', changed)]:
        marker = '/* ' + label + ' */'
        assert fixture.count(marker) == 1
        fixture = fixture.replace(marker, code.replace(NAME, label, 1))
    test.write_text(fixture)
    path.write_text(source.replace(current, changed, 1))
