"""Reserve shadow depths and reuse the single scratch color image at each size."""
from pathlib import Path
from prepare_xbe_perf import function, once


DECL = '    bool CreateTargetResource(Target& t, const Surface& s);'
FIELDS = '''    // UC_SHADOW_DEPTH_RESERVE: unused depth images and one disposable color per size.
    struct ShadowBucket {
        uint32_t side, capacity, count = 0, width = 0;
        std::array<ComPtr<ID3D12Resource>, 64> images{};
        ComPtr<ID3D12Resource> color;
    };
    std::array<ShadowBucket, 4> shadow_depths_{{{32, 64}, {64, 16}, {128, 8}, {256, 4}}};
    void WarmShadowDepths();
    bool DropShadowDepths();
    void KeepShadowColor(const Target& t);
    bool CreateTargetResource(Target& t, const Surface& s, uint64_t* warm_budget = nullptr);'''
METHODS = '''bool D3D12Backend::DropShadowDepths() {
    // The optional fog attachment is also scale-specific and unissued.
    bool released = fog_reserve_ != nullptr;
    fog_reserve_.Reset();
    for (auto& bucket : shadow_depths_) {
        if (bucket.color) { bucket.color.Reset(); released = true; }
        released |= bucket.count != 0;
        while (bucket.count) bucket.images[--bucket.count].Reset();
    }
    return released;
}

void D3D12Backend::KeepShadowColor(const Target& t) {
    // The caster uses physical zero for a disposable color attachment. Its
    // original frame keeps its fence pin. Only the image survives a size swap.
    if (ext_ || t.depth || t.data != mem::VirtualFromPhysical(0) || t.gw != t.gh ||
        t.fmt != kBgra || t.samples != 1 || t.state != D3D12_RESOURCE_STATE_RENDER_TARGET ||
        t.res.Get() == front_source_.Get()) return;
    for (auto& bucket : shadow_depths_) {
        if (bucket.side == t.gw && bucket.width == t.w && t.w == t.h) {
            bucket.color = t.res;
            return;
        }
    }
}

void D3D12Backend::WarmShadowDepths() {
    // Cold Canals: 64/16/8/4 square D24S8 targets. Build at the active render
    // scale, charging device allocation sizes. No view, clear or guest mapping yet.
    if (ext_ || !(scale_ >= 1.0f && scale_ <= 3.0f)) return;
    uint64_t budget = 32ull << 20;
    for (auto& bucket : shadow_depths_) {
        while (bucket.count < bucket.capacity) {
            Target image;
            image.depth = true;
            image.gw = image.gh = bucket.side;
            if (!CreateTargetResource(image, Surface{}, &budget)) {
                DropShadowDepths();
                return;
            }
            bucket.width = image.w;
            bucket.images[bucket.count++] = std::move(image.res);
        }
        if (!bucket.color) {
            Target color;
            color.depth = false;
            color.gw = color.gh = bucket.side;
            if (!CreateTargetResource(color, Surface{}, &budget)) {
                DropShadowDepths();
                return;
            }
            bucket.color = std::move(color.res);
        }
    }
}

'''
ALLOC = '''    const bool made = SUCCEEDED(dev_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &td, t.state, &cv,
                                                   IID_PPV_ARGS(&t.res)));'''
RESERVE = '''    if (warm_budget) {
        if (td.SampleDesc.Count != 1) return false;
        const uint64_t bytes = dev_->GetResourceAllocationInfo(0, 1, &td).SizeInBytes;
        if (!bytes || bytes > *warm_budget) return false;
        *warm_budget -= bytes;
    } else if (!ext_ && t.gw == t.gh && td.SampleDesc.Count == 1) {
        // A retained peer can temporarily override scale_ between settings changes.
        for (auto& bucket : shadow_depths_) {
            if (bucket.side != t.gw || bucket.width != t.w || bucket.width != t.h) continue;
            if (t.depth && bucket.count) t.res = std::move(bucket.images[--bucket.count]);
            // CreateTargetView records the full black clear on the same direct queue.
            else if (!t.depth && !s.data && td.Format == kBgra && bucket.color)
                t.res = std::move(bucket.color);
            else continue;
            t.samples = 1;
            return true;
        }
    }
    const auto allocate = [&] {
        return dev_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &td, t.state, &cv, IID_PPV_ARGS(&t.res));
    };
    HRESULT result = allocate();
    if (result == E_OUTOFMEMORY && !warm_budget && DropShadowDepths()) result = allocate();
    const bool made = SUCCEEDED(result);'''
CREATE = 'bool D3D12Backend::CreateTargetResource(Target& t, const Surface& s'
INIT = '    WarmShadowDepths();\n    Begin();'
SCALE = '    if (std::fabs(want - scale_) > 1e-4f) {'
PIN = '    CurrentFrame().garbage.push_back(it->second.res);'
KEEP = PIN + '\n    KeepShadowColor(it->second);'


def transform(source):
    if 'UC_SHADOW_DEPTH_RESERVE' in source:
        for part in (FIELDS, METHODS, RESERVE, CREATE + ', uint64_t* warm_budget) {',
                     INIT, KEEP, SCALE + '\n        DropShadowDepths();'):
            assert source.count(part) == 1, 'partial shadow reserve'
        return source
    body = function(source, CREATE)
    # The warm and live paths build the same descriptor and optimized clear value.
    # Review any future dependence on guest surface data before warming it.
    assert body.count('s, t.depth') == 1 and 's.' not in body
    assert 'td.SampleDesc.Count=DesiredSamples(t);' in body
    assert 'td.Format = DXGI_FORMAT_R24G8_TYPELESS;' in body
    assert 'cv.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;' in body
    assert 't.state = D3D12_RESOURCE_STATE_DEPTH_WRITE;' in body
    changed = once(body, CREATE + ') {', CREATE + ', uint64_t* warm_budget) {')
    source = once(source, body, METHODS + once(changed, ALLOC, RESERVE))
    source = once(source, DECL, FIELDS)
    release = function(source, 'void D3D12Backend::ReleaseTarget(')
    source = once(source, release, once(release, PIN, KEEP))
    assert 'ClearRenderTargetView(' in function(source, 'bool D3D12Backend::CreateTargetView(')
    init = function(source, 'bool D3D12Backend::Init(')
    assert init.index('LoadSettings();') < init.index('WarmPipelines(') < init.index('    Begin();')
    source = once(source, init, once(init, '    Begin();', INIT))
    return once(source, SCALE, SCALE + '\n        DropShadowDepths();')


def fixture(source):
    assert transform(source) == source
    test = Path(__file__).with_name('test_xbe_shadow_pool.cpp').read_text()
    test = once(test, '// PRODUCTION_FIELDS', FIELDS)
    helpers = [function(source, sig) for sig in ('D3D12_RESOURCE_DESC Texture2DDesc(',
               'bool D3D12Backend::DropShadowDepths(', 'void D3D12Backend::KeepShadowColor(',
               'void D3D12Backend::WarmShadowDepths(', CREATE)]
    return once(test, '// PRODUCTION_METHODS', '\n\n'.join(helpers))


def prepare(area):
    compat = Path(area) / 'src/compat'
    path = compat / 'd3d12.cpp'
    changed = transform(path.read_text())
    test = fixture(changed)
    path.write_text(changed)
    (compat / 'test_shadow_pool.cpp').write_text(test)
