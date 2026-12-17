"""Fold full Adler-32 blocks in the guest archive reader using SSE2."""
from pathlib import Path
import hashlib
import re


SHA = 'af276902676502e15ad10bcc013eb2e92fc2077fb0f13c791736a22af6f2c17e'
NAME = '__imp__sub_002368E0'
INCLUDES = '''#include "kernel/memory.h"
#include "xbe_input_memory.h"
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif
'''
LOOP = '''	// UC_ADLER_BLOCKS: retain the last original iteration, tail and reduction.
#if defined(__SSE2__) || defined(_M_X64)
	if (ctx.edx >= 4 && ctx.edx <= 5552 / 16 &&
		uint64_t(ctx.esi) + ctx.edx * 16u <= mem::kUserHigh &&
		TrialGuestReadable(ctx.esi, ctx.edx * 16u)) {
		const uint32_t blocks = ctx.edx - 1;
		const __m128i zero = _mm_setzero_si128();
		const __m128i lo = _mm_setr_epi16(16,15,14,13,12,11,10,9);
		const __m128i hi = _mm_setr_epi16(8,7,6,5,4,3,2,1);
		__m128i sums = zero, weighted = zero;
		for (uint32_t i = 0; i < blocks; ++i) {
			const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(base + ctx.esi + i * 16u));
			// Every preceding byte contributes to all 16 prefix sums in this block.
			weighted = _mm_add_epi32(weighted, _mm_slli_epi32(sums, 4));
			weighted = _mm_add_epi32(weighted, _mm_madd_epi16(_mm_unpacklo_epi8(v, zero), lo));
			weighted = _mm_add_epi32(weighted, _mm_madd_epi16(_mm_unpackhi_epi8(v, zero), hi));
			sums = _mm_add_epi32(sums, _mm_sad_epu8(v, zero));
			X86_BARRIER();
		}
		weighted = _mm_add_epi32(weighted, _mm_srli_si128(weighted, 8));
		weighted = _mm_add_epi32(weighted, _mm_srli_si128(weighted, 4));
		sums = _mm_add_epi32(sums, _mm_srli_si128(sums, 8));
		ctx.edi += blocks * 16u * ctx.ecx + uint32_t(_mm_cvtsi128_si32(weighted));
		ctx.ecx += uint32_t(_mm_cvtsi128_si32(sums));
		ctx.esi += blocks * 16u;
		ctx.edx = 1;
	}
#endif
'''


def prepare(area):
    area = Path(area)
    path = area/'generated/game/x86_recomp.58.cpp'
    source = path.read_text()
    matches = re.findall(r'^X86_FUNC\(' + NAME + r'\) \{.*?^\}', source, re.M | re.S)
    assert len(matches) == 1, NAME
    current = matches[0]
    original = current.replace(LOOP, '', 1)
    assert hashlib.sha256(original.encode()).hexdigest() == SHA, '2368E0 guest ABI drift'
    jump = '	// 00236938 jmp 0x00236940\n'
    assert original.count(jump) == 1
    changed = original.replace(jump, LOOP + jump)
    assert current in (original, changed)
    if INCLUDES not in source:
        source = INCLUDES + source
    fixture = Path(__file__).with_name('test_xbe_adler.cpp').read_text()
    for label, code in [('Before', original), ('After', changed)]:
        marker = '/* ' + label + ' */'
        assert fixture.count(marker) == 1
        fixture = fixture.replace(marker, code.replace(NAME, label, 1))
    (area/'src/compat/test_adler.cpp').write_text(fixture)
    path.write_text(source.replace(current, changed, 1))
