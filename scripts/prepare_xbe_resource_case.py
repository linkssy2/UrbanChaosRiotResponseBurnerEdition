"""Inline the single-byte CRT path only inside the resource-key loop."""
import hashlib
from pathlib import Path
import re

from prepare_xbe_inflate import body
from prepare_xbe_perf import once

RESOLVER = '__imp__sub_0022B280'
LEAF = '__imp__sub_002D8237'
RESOLVER_SHA = '20eda814167663ad4af062546bfbf76d3c20e8499103e112ba5f50618017a061'
LEAF_SHA = 'bb796de3851df79a3b5844232bf347c2055fb30bccd468a27200acf73016bc8e'
WRAPPER = 'X86_WEAK_FUNC(sub_002D8237, __imp__sub_002D8237)'
CALL = '\tX86_PUSH32(0x22B2CCu); sub_002D8237(ctx, base);'
INLINE = '''	// UC_RESOURCE_CASE: keep the guest call frame, signed index and live CRT table.
	X86_PUSH32(0x22B2CCu);
	if (int32_t(X86_MEM32(0x504B90u)) > 1) {
		sub_002D8237(ctx, base);
	} else {
		X86_PUSH32(ctx.esi);
		ctx.esi = X86_MEM32(ctx.esp + 8u);
		ctx.eax = X86_MEM32(0x504B88u);
		ctx.eax = ctx.esi + ((X86_MEM8(ctx.eax + 2u * ctx.esi) & 1u) << 5);
		ctx.esi = X86_MEM32(ctx.esp);
		ctx.esp += 8;
	}'''


def transform(source, crt):
    current = body(source, RESOLVER)
    original = current.replace(INLINE, CALL, 1)
    leaf = body(crt, LEAF)
    assert hashlib.sha256(original.encode()).hexdigest() == RESOLVER_SHA, '22B280 resolver drift'
    assert hashlib.sha256(leaf.encode()).hexdigest() == LEAF_SHA, '2D8237 locale/ABI drift'
    assert crt.count(leaf + '\n' + WRAPPER) == 1, 'traced or overridden 2D8237'
    changed = once(original, CALL, INLINE)
    assert current in (original, changed)
    fixture = Path(__file__).with_name('test_xbe_resource_case.cpp').read_text()
    fixture = once(fixture, '/* CRT */', leaf + '\n' + WRAPPER)
    # Stop before the first string constructor overwrites the CRT stack scratch.
    for label, code in [('Before', original), ('After', changed)]:
        prefix = code[code.index('\tX86_LOAD_FLAGS();'):code.index('\t// 0022B319 push eax')]
        fixture = once(fixture, '/* ' + label + ' */', prefix)
    return once(source, current, changed), fixture


def prepare(area):
    area = Path(area)
    path = area/'generated/game/x86_recomp.57.cpp'
    crt = path.with_name('x86_recomp.78.cpp').read_text()
    address = re.compile(rb'002D8237\b', re.I)
    assert not address.search(path.with_name('image_symbols.h').read_bytes())
    for p in (area/'src').rglob('*'):
        if p.suffix in ('.cpp', '.h', '.inc', '.c') and not p.name.startswith('test_'):
            assert not address.search(p.read_bytes()), f'2D8237 override in {p}'
    changed, fixture = transform(path.read_text(), crt)
    (area/'src/compat/test_resource_case.cpp').write_text(fixture)
    path.write_text(changed)
