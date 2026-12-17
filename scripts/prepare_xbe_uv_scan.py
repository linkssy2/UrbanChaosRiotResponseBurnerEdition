"""Classify wrapped sampler UVs without reading past an individual float2."""
from pathlib import Path
from prepare_xbe_perf import function, once


INCLUDES = '''#include <bit>
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif
'''
OLD_REG = '''    for (int r = 0; r < 16; r++) {
        const VertexElement& e = a.elements[size_t(r)];
        if (!(a.regs >> r & 1) || e.format != DXGI_FORMAT_R32G32_FLOAT) continue;'''
NEW_REG = '''    for (unsigned regs = a.regs; regs; regs &= regs - 1) {
        const VertexElement& e = a.elements[std::countr_zero(regs)];
        if (e.format != DXGI_FORMAT_R32G32_FLOAT) continue;'''
OLD_SCAN = '''            float uv[2];
            std::memcpy(uv, vb.src + size_t(v) * vb.stride + e.offset, sizeof(uv));
            if (!(uv[0] >= kLo && uv[0] <= kHi && uv[1] >= kLo && uv[1] <= kHi)) return false;'''
NEW_SCAN = '''#if defined(__SSE2__) || defined(_M_X64)
            // UC_UV_SCAN: ordered comparisons reject NaNs. Keep the first failing vertex as the last read.
            __m128 uv = _mm_setzero_ps();
            std::memcpy(&uv, vb.src + size_t(v) * vb.stride + e.offset, 8);
            const __m128 ok = _mm_and_ps(_mm_cmpge_ps(uv, _mm_set1_ps(kLo)), _mm_cmple_ps(uv, _mm_set1_ps(kHi)));
            if (_mm_movemask_ps(ok) != 15) return false;
#else
''' + OLD_SCAN + '''
#endif'''
LOOP = '        for (uint32_t v = 0; v < a.vertex_count; v++) {'
SAFE_LOOP = '''        if (uint64_t(a.vertex_count - 1) * vb.stride + e.offset + 8 > vb.bytes) return false;
''' + LOOP


def prepare(area):
    path = Path(area)/'src/compat/d3d12.cpp'
    source = path.read_text()
    current = function(source, 'bool UnitTexcoords(')
    base = current.replace(NEW_REG, OLD_REG).replace(NEW_SCAN, OLD_SCAN).replace(SAFE_LOOP, LOOP)
    changed = once(once(once(base, OLD_REG, NEW_REG), OLD_SCAN, NEW_SCAN), LOOP, SAFE_LOOP)
    assert current in (base, changed)
    wrap = 'constexpr uint32_t kTaddressWrap = 1;'
    assert source.count(wrap) == 1
    if INCLUDES not in source:
        source = once(source, '#include <algorithm>', INCLUDES + '#include <algorithm>')
    fixture = Path(__file__).with_name('test_xbe_uv_scan.cpp').read_text()
    fixture = once(fixture, '/* UV_INCLUDES */', INCLUDES)
    fixture = once(fixture, '/* UV_BASE */', wrap + '\n' + base.replace('UnitTexcoords(', 'Baseline('))
    fixture = once(fixture, '/* UV_CURRENT */', changed)
    path.with_name('test_uv_scan.cpp').write_text(fixture)
    path.write_text(once(source, current, changed))
