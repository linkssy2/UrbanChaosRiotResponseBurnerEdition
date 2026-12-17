"""Skip unchanged fixed-function state in the threaded renderer."""
from pathlib import Path
import re

from prepare_xbe_perf import function, once
from prepare_xbe_state_costs import replay


OLD_SYNC = '''void SyncDeferred() {
    // deferred states live in the title's memory, the inline SetRenderState and SetTextureStageState write them
    for (uint32_t i = gpu::kRsDeferredFirst; i < gpu::kRsComplexFirst; i++) g_state.rs[i] = R32(kRenderState + i * 4);
    for (int s = 0; s < 4; s++)
        for (uint32_t i = 0; i < gpu::kTssBumpEnvMat00; i++) g_state.tss[s][i] = R32(kTextureState + (s * kStageStates + i) * 4);
}'''
SYNC = '''void SyncDeferred() {
    // Read every deferred word on every draw. The title can change them inline.
    static_assert(kStageStates == 32 && gpu::kTssBumpEnvMat00 <= kStageStates);
    constexpr uint32_t first = gpu::kRsDeferredFirst;
    constexpr uint32_t count = gpu::kRsComplexFirst - first;
    std::memcpy(g_state.rs.data() + first, HostPtr(kRenderState + first * 4), count * 4);
    for (uint32_t stage = 0; stage < 4; ++stage)
        std::memcpy(g_state.tss[stage].data(), HostPtr(kTextureState + stage * kStageStates * 4),
                    gpu::kTssBumpEnvMat00 * 4);
}'''

TRACK = '''        // UC_FIXED_DIRTY: only the device writers below opt into tracking.
        const bool stable = s.fixed_tracked && !s.fixed_dirty && s.simple_tracked && simple_source_ == &s;
        SendSimple(s);
        if (s.fixed_tracked) s.fixed_dirty = false;'''
SKIP = '''            size_t off = r.off;
            if (stable && off >= At(s, &s.transforms) && off < At(s, &s.material)) continue;
            if (stable && off == At(s, &s.material)) {
                // The last partial light shares a block with independently mutable fields.
                constexpr size_t prefix = offsetof(State, light_enable) - offsetof(State, material);
                off += prefix & ~size_t(63);
            }'''


def transport(source):
    return once(replay(source), '    State sent_{},state_{};', '''    uint64_t vsc_revision_=1;
    const State* simple_source_=nullptr;
    State sent_{},state_{};''')


def prepare(area):
    src = Path(area)/'src'
    state = src/'gpu/state.h'
    dev = src/'compat/d3d8.cpp'
    render = src/'compat/render_thread.cpp'
    header, device, current = state.read_text(), dev.read_text(), render.read_text()
    assert function(device, 'void SyncDeferred()') in (OLD_SYNC, SYNC)
    device = device.replace(OLD_SYNC, SYNC)
    # Refuse to skip ranges if the producer acquires a new writer.
    writes = [line for line in device.splitlines() if re.search(r'g_state\.(transforms|material|lights)\b', line)]
    assert len(writes) == 3 and all(line.lstrip().startswith('std::memcpy(g_state.') for line in writes)
    if 'bool fixed_tracked' not in header:
        header = once(header, '    bool vsc_tracked = false;', '''    bool vsc_tracked = false;
    bool fixed_tracked = false;
    mutable bool fixed_dirty = true;''')
    if 'g_state.fixed_tracked' not in device:
        device = once(device, '    g_state.TrackSimple();', '''    g_state.TrackSimple();
    g_state.fixed_tracked = true;''')
        for line in writes:
            indent = line[:len(line) - len(line.lstrip())]
            device = once(device, line, line + '\n' + indent + 'g_state.fixed_dirty = true;')
    assert all(line + '\n' + re.match(r'\s*', line).group() + 'g_state.fixed_dirty = true;' in device for line in writes)
    simple, offset = '        SendSimple(s);', '            size_t off = r.off;'
    base = current.replace(TRACK, simple).replace(SKIP, offset)
    changed = once(once(base, simple, TRACK), offset, SKIP)
    assert current in (base, changed)
    local = Path(__file__).parent
    shared = (local/'test_xbe_vertex_constant_costs.cpp').read_text()
    fixture = shared[:shared.index('namespace xdk')] + shared[shared.index('static const auto ranges ='):shared.index('static void WritersAndReplay()')]
    fixture = once(fixture, '/* BASELINE_TRANSPORT */', transport(base))
    fixture = once(fixture, '/* CANDIDATE_TRANSPORT */', transport(changed))
    fixture += (local/'test_xbe_fixed_state.cpp').read_text()
    fixture = once(fixture, '/* OLD_SYNC */', OLD_SYNC.replace('SyncDeferred', 'Before'))
    fixture = once(fixture, '/* SYNC */', SYNC.replace('SyncDeferred', 'After'))
    state.write_text(header)
    dev.write_text(device)
    render.write_text(changed)
    (src/'compat/test_fixed_state.cpp').write_text(fixture)
