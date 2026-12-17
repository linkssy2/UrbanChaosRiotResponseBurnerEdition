"""Stage the exact presented surface for next frame's blocking brightness lock."""
from pathlib import Path
from prepare_xbe_perf import once, function


FIELDS = '''    Late front_copy_;
    ComPtr<ID3D12Resource> front_source_;
    uint32_t front_data_ = 0;
    uint64_t front_epoch_ = 0;
    bool front_requested_ = false;
    void CopyFront(Target* t);
    bool ReadFront(Target& t);
'''
# Use the same resolve, filter and footprint as Sync, on the render thread.
# The dedicated slot is never published to NOOVERWRITE consumers.
METHODS = '''void D3D12Backend::CopyFront(Target* t) {
    front_source_.Reset();
    const bool wanted = front_requested_;
    front_requested_ = false;
    front_data_ = t ? t->data : 0;
    if (!wanted || !t || !t->drawn || ext_ || cap_ || t->fmt != kBgra) return;
    auto& l = front_copy_;
    if (l.gw != t->gw || l.gh != t->gh) ResetLate(l, *t);
    ID3D12Resource* src = PrepareLateSource(*t, l);
    if (!src) return;
    l.fence[0] = 0;
    RecordLateCopy(l, 0, src);
    if (l.fence[0]) {
        front_source_ = t->res;
        front_epoch_ = DirtyEpoch(t->data);
    }
}

bool D3D12Backend::ReadFront(Target& t) {
    if (t.data != front_data_) return false;
    front_requested_ = true;
    auto& l = front_copy_;
    // This lock must see exactly the requested surface. Never use a merely
    // recent frame, publish pending queries early or skip an unfinished copy.
    if (!front_source_ || front_source_.Get() != t.res.Get() || t.gw != l.gw || t.gh != l.gh ||
        !l.fence[0] || l.frame[0] + 1 != presents_ || DirtyEpoch(t.data) != front_epoch_ ||
        ext_ || cap_ || !reports_.empty()) return false;
    const auto completed = fence_->GetCompletedValue();
    if (completed < l.fence[0] || completed == UINT64_MAX) return false;
    uint8_t* pixels = nullptr;
    D3D12_RANGE range{0, size_t(l.row_pitch) * (l.gh - 1) + l.gw * 4};
    if (FAILED(l.rb[0]->Map(0, &range, reinterpret_cast<void**>(&pixels)))) return false;
    t.read.resize(size_t(t.gw) * t.gh * 4);
    for (uint32_t y = 0; y < t.gh; ++y)
        std::memcpy(t.read.data() + size_t(y) * t.gw * 4, pixels + size_t(y) * l.row_pitch, t.gw * 4);
    D3D12_RANGE none{0, 0};
    l.rb[0]->Unmap(0, &none);
    front_source_.Reset();
    return true;
}

'''

def patch(source):
    slot = '    std::unordered_map<uint32_t, Late> late_;'
    show = '    DrawFrame(t, bi, front);'
    write = 'void D3D12Backend::InvalidateMsaa(Target& t) {'
    sync = 'void D3D12Backend::Sync(uint32_t data, uint32_t) {'
    if FIELDS in source:
        assert METHODS in source and '    CopyFront(t);\n' + show in source
        assert 'if (ReadFront(t)) {' in function(source, sync)
        return source

    source = once(source, slot, FIELDS + slot)
    # DrawFrame switches to ImGui's descriptor heap. Record before that switch.
    source = once(source, show, '    CopyFront(t);\n' + show)
    # All render-target writes already revoke the resolved MSAA image,
    # including writes to a single-sample surface.
    source = once(source, write, write +
                  '\n    if (front_source_.Get() == t.res.Get()) front_source_.Reset();')
    source = once(source, sync, METHODS + sync)
    body = function(source, sync)
    first = body.index('    // src.down, when there is one')
    last = body.index('    // color targets', first)
    original = body[first:last]
    assert 'PrepareCopySource(t, {}, true)' in original and 'ReadBack(' in original
    fallback = ''.join('    ' + line for line in original.splitlines(True))
    branch = """    if (ReadFront(t)) {
        // Sync normally flushes here. Keep overlapping the GPU with the title
        // even when its exact pixels are ready, without retiring live uploads.
        MaybeSplitDrawBatch(true);
    } else {
"""
    return once(source, original, branch + fallback + '    }\n')


def prepare(area):
    path = Path(area) / 'src/compat/d3d12.cpp'
    changed = patch(path.read_text())
    assert patch(changed) == changed
    path.write_text(changed)
