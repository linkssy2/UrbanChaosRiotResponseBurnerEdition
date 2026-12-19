"""Redraw the guest loading screen at existing archive progress callbacks."""
import hashlib
from pathlib import Path

from prepare_xbe_inflate import body

NAME = '__imp__sub_00064EA0'
DRAW = '__imp__sub_00064BF0'
SHA = '7638a9009243ca272320a991dff21561d8f23a7cff53b481408eed13248c6d08'
PREVIOUS_SHA = ('c73af8dde6af0778dceb76aee044d764ce07121939a739127296aaa5639f6086',
                '460228edf75ccd519885aa1a25f9c07208c74601071b76d13ebc0044acd76506')
DRAW_SHA = '1c034d1c73d8f4f15aaf346a6ce2165af292939b2cac38c5b1dc8a946a8cfb7d'


def transform(original):
    assert hashlib.sha256(original.encode()).hexdigest() == SHA, '64EA0 guest ABI drift'
    # Keep input service, forced draws and the original 200 ms animation clock.
    changed = original.replace('\ttry {', '''\ttry {
    // UC_LOADING_PROGRESS
    using LoadingClock = std::chrono::steady_clock;
    static thread_local LoadingClock::time_point presented{};
    static thread_local uint32_t full_stamp = 0;
    constexpr float interval = 1.0f / 120.0f;
    const auto ordinary = [&] {
        return ctx.esi == 0x4E8364u && X86_MEM32(ctx.esi + 28u) == 0 &&
            X86_MEM32(0x44C5FCu) == 0x3E4CCCCDu && !X86_MEM32(x86_frame + 4u) &&
            !X86_MEM32(x86_frame + 8u) && !X86_MEM32(x86_frame + 12u);
    };
    const auto archive = [](uint32_t caller) {
        return caller == 0x8E061u || caller == 0x8DAF8u ||
               caller == 0x895DDu || caller == 0x946CDu;
    };
    struct LoadingPreview {
        uint8_t* base;
        uint32_t mode = 0, alpha = 0, icon_deadline = 0;
        bool active = false;
        ~LoadingPreview() {
            if (!active) return;
            X86_MEM32(0x4E8364u + 8u) = mode;
            X86_MEM32(0x4E8364u + 16u) = alpha;
            X86_MEM32(0x515460u) = icon_deadline;
        }
    } preview{base};''', 1)
    changed = changed.replace('\t// 00064F37 jnb 0x00064F41', '''    // If a full present consumed its own deadline, the next read would
    // immediately present again. Defer only a repeat for the same stamp.
    // A preview must never postpone a normal 200 ms update.
    if (!cf && full_stamp && ordinary() && archive(X86_MEM32(x86_frame)) &&
        X86_MEM32(ctx.esi + 20u) == full_stamp && X86_MEM32(ctx.esi + 8u) <= 1 &&
        X86_MEM32(ctx.esi + 16u) <= 0x3F800000u && ctx.xmm[1].u[0] < 0x7F800000u &&
        LoadingClock::now() - presented < std::chrono::duration<float>(interval))
        goto loc_000650B2;
\t// 00064F37 jnb 0x00064F41''', 1)
    changed = changed.replace(
        '\t// 00064F3B jz 0x000650B2\n\tif (((uint8_t)(ca & cb)) == 0) { goto loc_000650B2; }',
        '''    if (((uint8_t)(ca & cb)) == 0) {
        if (!ordinary()) goto loc_000650B2;
        const uint32_t caller = X86_MEM32(x86_frame);
        const float now = ctx.xmm[1].f[0], last = X86_MEMF32(ctx.esi + 20u);
        if (!(last >= 0.0f && now > last && now < ctx.xmm[0].f[0])) goto loc_000650B2;
        preview.mode = X86_MEM32(ctx.esi + 8u);
        preview.alpha = X86_MEM32(ctx.esi + 16u);
        // The transition loop can finish an already invisible fade via the
        // original mode 2 -> 3 path. Never shorten a visible fade-out.
        if (caller == 0x5C389u && preview.mode == 2 && preview.alpha == 0) goto loc_00064F41;
        if (!archive(caller)) goto loc_000650B2;
        if (preview.mode > 1 || preview.alpha > 0x3F800000u || now < last + interval ||
            LoadingClock::now() - presented < std::chrono::duration<float>(interval)) goto loc_000650B2;
        preview.active = true;
        // 64BF0 advances the flag image only when now > its deadline.
        // Hold the same image until a full update, including on unwind.
        preview.icon_deadline = X86_MEM32(0x515460u);
        X86_MEM32(0x515460u) = ctx.xmm[1].u[0];
    }''', 1)
    # A paced present can consume the whole interval. Start the next preview
    # interval on return, so the next archive read cannot immediately redraw.
    changed = changed.replace('loc_000650A7:', '''    presented = LoadingClock::now();
    full_stamp = preview.active ? 0 : X86_MEM32(ctx.esp + 8u);
loc_000650A7:''', 1)
    stamp = '\t// 000650AD movss [esi+0x14], xmm0'
    return changed.replace(stamp, '    if (preview.active) goto loc_000650B2;\n' + stamp, 1)


def prepare(area):
    area = Path(area)
    path = area/'generated/game/x86_recomp.9.cpp'
    test = area/'src/compat/test_loading_progress.cpp'
    source = path.read_text()
    current = body(source, NAME)
    draw = body(source, DRAW)
    assert hashlib.sha256(draw.encode()).hexdigest() == DRAW_SHA, '64BF0 guest ABI drift'
    original = current
    if 'UC_LOADING_PROGRESS' in current:
        original = body(test.read_text(), 'Before').replace('X86_FUNC(Before)', 'X86_FUNC(' + NAME + ')')
    changed = transform(original)
    assert current in (original, changed) or hashlib.sha256(current.encode()).hexdigest() in PREVIOUS_SHA
    fixture = Path(__file__).with_name('test_xbe_loading_progress.cpp').read_text()
    for label, code in [('sub_00064BF0', draw.replace(DRAW, 'sub_00064BF0', 1)),
                        ('Before', original), ('After', changed.replace('std::chrono::steady_clock', 'TestClock'))]:
        marker = '/* ' + label + ' */'
        assert fixture.count(marker) == 1
        fixture = fixture.replace(marker, code.replace(NAME, label, 1))
    test.write_text(fixture)
    if '#include <chrono>' not in source:
        source = '#include <chrono>\n' + source
    path.write_text(source.replace(current, changed, 1))
