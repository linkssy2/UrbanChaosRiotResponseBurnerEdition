"""Build the observed graphics pipelines from the renderer's validated shader set."""
import hashlib
from pathlib import Path
from prepare_xbe_perf import function, once


SHADOW = '''// This position-only caster writes depth. Its pixel program has no
// side effects except the dynamic alpha test, checked again on each draw.
bool ShadowDepthKey(const PsoKey& k) {
    return k.vs == 0xf506f535956e266aULL && k.ps == 0xc435c2ffd9c7733aULL &&
           k.has_rt && k.has_ds && k.samples == 1 && k.regs == 1 && k.topo == 2 &&
           k.zen && k.zwrite && !k.wmask && !k.blend && !k.sten;
}

ID3D12PipelineState* FindShadowDepth(const auto& pipelines, const PsoKey& k,
                                    bool alphaAlways, bool counting, bool custom) {
    if (!ShadowDepthKey(k) || !alphaAlways || counting || custom) return nullptr;
    PsoKey depth;
    std::memcpy(&depth, &k, sizeof(k));
    depth.ps = 0;
    const auto it = pipelines.find(Hash(&depth, sizeof(depth)));
    return it == pipelines.end() ? nullptr : it->second.Get();
}'''

SELECT = '''    ID3D12PipelineState* pso = nullptr;
    if (!k.wmask)
        pso = FindShadowDepth(psos_, k,
            !SimpleState(s, kMAlphaTestEnable) || Cmp(SimpleState(s, kMAlphaFunc)) == D3D12_COMPARISON_FUNC_ALWAYS,
            SimpleState(s, kMCountEnable) != 0, ext_ || cap_ || smooth_tone || analytic_fog || coop_aim_blur);
    const bool depthOnly = pso != nullptr;
    if (!depthOnly) pso = EnsurePipeline(k, sh.vs_code, sh.ps_code);'''

HASH_CACHE = '''// Keep hashes only. Every draw still checks eligibility and looks up its pipeline.
template<class Key> struct LastKeyHash {
    uint8_t bytes[sizeof(Key)]{};
    uint64_t value = 0;
    bool valid = false;

    uint64_t Get(const Key& key) {
        if (!valid || std::memcmp(bytes, &key, sizeof(key))) {
            value = Hash(&key, sizeof(key));
            std::memcpy(bytes, &key, sizeof(key));
            valid = true;
        }
        return value;
    }
};'''
HASH_FIELDS = '''    LastKeyHash<PixelKey> pixel_hash_;
    LastKeyHash<PsoKey> pipeline_hash_;
    LastKeyHash<PsoKey> shadow_depth_hash_;'''
PIXEL_HASH = '    sh.pkey = pixel_hash_.Get(pk);'
# Upgrade the previously staged variant without changing its qualification checks.
HASHED_SHADOW = once(SHADOW, 'const auto& pipelines, const PsoKey& k,',
                     'const auto& pipelines, const PsoKey& k, LastKeyHash<PsoKey>& cache,')
HASHED_SHADOW = once(HASHED_SHADOW, 'Hash(&depth, sizeof(depth))', 'cache.Get(depth)')
HASHED_SELECT = once(SELECT, 'FindShadowDepth(psos_, k,', 'FindShadowDepth(psos_, k, shadow_depth_hash_,')

BATCH = 'uc_xbe_shader_cache::PipelineWarmBatch'
DECL = '    void WarmPipelines(uint32_t samples, ' + BATCH + '& batch);'
WARM = '''void D3D12Backend::WarmPipelines(uint32_t samples, uc_xbe_shader_cache::PipelineWarmBatch& batch) {
    static constexpr PsoKey states[] = {
#include "xbe_pipeline_seed.inc"
    };
    // BuildPipelineKey clears the trailing padding included in the draw hash.
    static_assert(sizeof(PsoKey) == 192 && offsetof(PsoKey, samples) == 184);
    for (const auto& state : states) {
        auto vs = blobs_.find(state.vs), ps = blobs_.find(state.ps);
        if (vs == blobs_.end() || ps == blobs_.end() || !vs->second || !ps->second) continue;
        PsoKey key;
        std::memset(&key, 0, sizeof(key));
        std::memcpy(&key, &state, offsetof(PsoKey, samples));
        key.samples = state.samples == 1 ? 1 : samples;
        EnsurePipeline(key, vs->second.Get(), ps->second.Get(), &batch);
        if (ShadowDepthKey(key)) {
            key.ps = 0;
            EnsurePipeline(key, vs->second.Get(), nullptr, &batch);
        }
    }
    batch.Start(dev_.Get());
}'''


def shadow_draws(source):
    if HASH_CACHE in source:
        assert all(part in source for part in (HASH_FIELDS, HASHED_SHADOW, HASHED_SELECT, PIXEL_HASH, 'pipeline_hash_.Get(k)'))
        return source
    source = add_shadow_pipeline(source)
    source = once(source, 'struct PsoKey {', HASH_CACHE + '\n\nstruct PsoKey {')
    source = once(source, DECL, HASH_FIELDS + '\n' + DECL)
    source = once(source, '    sh.pkey = Hash(&pk, sizeof(pk));', PIXEL_HASH)
    source = once(source, '    uint64_t h = Hash(&k, sizeof(k));', '    uint64_t h = pipeline_hash_.Get(k);')
    source = once(source, SHADOW, HASHED_SHADOW)
    return once(source, SELECT, HASHED_SELECT)


def add_shadow_pipeline(source):
    if SHADOW in source:
        assert SELECT in source
        return source
    old = '    d.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};'
    fill = function(source, 'void D3D12Backend::FillPipelineDesc(')
    source = once(source, fill, once(fill, old, '    if (ps) ' + old.strip()))
    source = once(source, WARM, SHADOW + '\n\n' + WARM)
    source = once(source, '    ID3D12PipelineState* pso = EnsurePipeline(k, sh.vs_code, sh.ps_code);', SELECT)
    # Keep texture uploads, surface transitions and target rebinds. Only
    # descriptor tables used by the absent pixel stage can be omitted.
    return once(source, '    SetTextureViewsAndSamplers(s, a, stages);',
                '    if (!depthOnly) SetTextureViewsAndSamplers(s, a, stages);')


def warm_passes(source):
    anchor = '        WarmPipelines(n < 32 && (msaa_support_ & (1u << n)) ? n : 1);'
    warm = '''        const uint32_t samples = n < 32 && (msaa_support_ & (1u << n)) ? n : 1;
        WarmPipelines(samples, batch);
        EnsureQueries();
        // Full-screen passes have a separate pipeline cache from ordinary draws.
        if (TrialDistanceFog && FogPrecisionRequired(TrialSmoothFog, TrialFogDistanceMode)) {
            WarmFogTarget(samples);
            const bool multi = samples > 1;
            EnsurePassPipeline(multi ? uc_msaa::kDepthRead : kDepthColorAliasHlsl,
                               multi ? "packed" : "psmain", kBgra, -1);
            const char* copy = multi ? kSmoothFogSampleCopyHlsl : kSmoothFogCopyHlsl;
            EnsurePassPipeline(copy, "psmain", kSmoothFogFormat, -1, samples);
            EnsurePassPipeline(copy, "psmain", kBgra, -1, samples);
        }'''
    if warm in source:
        return source
    return once(source, anchor, warm)


def transform(source):
    if WARM in source:
        return warm_passes(shadow_draws(source))
    signature = 'ID3D12PipelineState* EnsurePipeline(const PsoKey& k, ID3DBlob* vs, ID3DBlob* ps);'
    header = '#include "xbe_shader_cache.h"'
    source = once(source, header, header + '\n#include "xbe_pipeline_warm.h"')
    source = once(source, '    ' + signature, DECL + '\n    ' +
                  signature.replace('ps);', 'ps, ' + BATCH + '* warming = nullptr);'))
    init = '    trial_graphics::PublishMsaaSupport(msaa_support_);'
    source = once(source, init, init + '''
    uc_xbe_shader_cache::PipelineWarmBatch batch;
    if (!ext_) {
        const uint32_t n = trial_graphics::MsaaSamples();
        WarmPipelines(n < 32 && (msaa_support_ & (1u << n)) ? n : 1);
    }''')
    source = once(source, '    WarmHud();', '''    WarmHud();
#ifndef UC_BURNER_RELEASE // UC_RELEASE_GPU
    // The only remaining startup cost here is the wait and publishing results.
    const auto warm_start = PerfStart();
#endif // UC_RELEASE_GPU
    batch.Finish(psos_);
#ifndef UC_BURNER_RELEASE // UC_RELEASE_GPU
    g_perf.psos += batch.Size();
    if (batch.Size()) PerfAdd(g_perf.pipeline, warm_start);
#endif // UC_RELEASE_GPU''')
    old = function(source, 'ID3D12PipelineState* D3D12Backend::EnsurePipeline(')
    body = once(old, 'ID3DBlob* ps) {', 'ID3DBlob* ps, ' + BATCH + '* warming) {')
    anchor = '    ComPtr<ID3D12PipelineState> pso;'
    body = once(body, anchor, '''    if (warming) {
        warming->Add(h, d);
        return nullptr;
    }
''' + anchor)
    return warm_passes(shadow_draws(once(source, old, WARM + '\n\n' + body)))


def prepare(area):
    local = Path(__file__).parent
    # Pin the only pixel source accepted by ShadowDepthKey. A different
    # source hash at runtime always uses the ordinary pipeline.
    record = (local.parent/'packaging/shader-seed/v1-781afcaa12c85450.bin').read_bytes()
    length, data = record.split(b'4:main6:ps_5_0', 1)[1].split(b':', 1)
    pixel = data[:int(length)]
    assert hashlib.sha256(pixel).hexdigest() == '93fc0d664793c36f399352a60069e38f260be4e0d8dfe468a18877feee37e8f0'
    assert pixel.count(b'discard') == 1 and b'if (!ok) discard;' in pixel
    compat = Path(area) / 'src/compat'
    path = compat / 'd3d12.cpp'
    source = transform(path.read_text())
    assert transform(source) == source
    path.write_text(source)
    (compat/'xbe_pipeline_warm.h').write_text((local/'xbe_pipeline_warm.h').read_text())
    (compat/'xbe_pipeline_seed.inc').write_text((local/'xbe_pipeline_seed.inc').read_text())

    # The offline test uses the same hash, root signature and descriptor builder.
    start = source.index('struct PsoKey {')
    key = source[start:source.index('\n};', start)+3]
    shader_hash = function((compat/'shaders.cpp').read_text(), 'uint64_t Hash(const void*')
    shader_hash = once(shader_hash, 'uint64_t h) {', 'uint64_t h = 1469598103934665603ull) {\n    ++hash_calls;')
    header = (compat.parent/'gpu/shaders.h').read_text()
    pixel_key = header[header.index('enum TexKind :'):header.index('\n};', header.index('struct PixelKey {'))+3]
    functions = [function(source, name) for name in (
        'D3D12_BLEND Blend(', 'D3D12_BLEND_OP BlendOp(', 'D3D12_COMPARISON_FUNC Cmp(',
        'D3D12_STENCIL_OP StencilOp(', 'bool D3D12Backend::CreateRootSignature(',
        'uint32_t FillInputLayout(', 'D3D12_PRIMITIVE_TOPOLOGY_TYPE TopologyType(',
        'void FillDepthStencilDesc(', 'void D3D12Backend::FillPipelineDesc(',
        'ID3D12PipelineState* D3D12Backend::EnsurePipeline(')]
    fixture = (local/'test_xbe_pipeline_seed.inc').read_text()
    fixture = once(fixture, '/* KEY */', '\n'.join([key, pixel_key, shader_hash, HASH_CACHE]))
    fixture = once(fixture, '/* HASH_FIELDS */', HASH_FIELDS)
    fixture = once(fixture, '/* FUNCTIONS */', '\n'.join([*functions, HASHED_SHADOW, WARM]))
    fixture = once(fixture, '/* DEPTH_CHECK */', (local/'test_xbe_shadow_depth.inc').read_text())
    (compat/'test_xbe_pipeline_seed.inc').write_text(fixture)
    test = compat/'test_shader_cache.cpp'
    text = test.read_text()
    if '#include "test_xbe_pipeline_seed.inc"' not in text:
        entry = 'int main(int argc,char** argv){'
        text = once(text, entry, '#include "test_xbe_pipeline_seed.inc"\n' + entry)
        marker = '    if(argc==3&&std::string(argv[1])=="--seed-directory"){'
        text = once(text, marker, '''    if(argc==3&&std::string(argv[1])=="--pipeline-seed")
        return pipeline_test::Run(argv[2]);
''' + marker)
        test.write_text(text)
