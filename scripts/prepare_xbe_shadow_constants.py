"""Qualify the two position-only constant layouts used in Canals shadow draws."""
from pathlib import Path
import hashlib
import re

from prepare_xbe_perf import function, once


SEEDS = (
    ('v1-3e7c447a9a418352.bin', '1001f5f594d08a5648f6339ba0922ac4dd62b42b7cca90db3349374b81b78e79'),
    ('v1-b706d8bbe31cbb13.bin', 'af96f635347d26e2b716f91a8dc0b35a4d06ddb653d3008c3a2186b75d74a466'),
)
FIELDS = '''    // UC_SHADOW_CONSTANTS: separate from the complete upload and its revision.
    std::array<uint8_t, 96> shadow_vsc_{};
    D3D12_GPU_VIRTUAL_ADDRESS shadow_vsc_gpu_ = 0;
'''
SELECT = '''    Alloc vc{};
    D3D12_GPU_VIRTUAL_ADDRESS vsc_gpu;
    // These exact vs_5_0 programs only read c58..59 and c104..107.
    // Keep full allocation size and register offsets, even for a sparse write.
    if (!ext_ && (sh.vh == 0xf506f535956e266aULL || sh.vh == 0x344a3c805dd951f3ULL)) {
        static_assert(sizeof(s.vsc[0]) == 16 && sizeof(s.vsc) == 192 * 16);
        const auto* data = s.vsc.data();
        if (!shadow_vsc_gpu_ || std::memcmp(shadow_vsc_.data(), data + 58, 32) ||
            std::memcmp(shadow_vsc_.data() + 32, data + 104, 64)) {
            vc = Upload(sizeof(s.vsc), 256);
            std::memcpy(vc.cpu + 58 * 16, data + 58, 32);
            std::memcpy(vc.cpu + 104 * 16, data + 104, 64);
            std::memcpy(shadow_vsc_.data(), data + 58, 32);
            std::memcpy(shadow_vsc_.data() + 32, data + 104, 64);
            shadow_vsc_gpu_ = vc.gpu;
        }
        vsc_gpu = shadow_vsc_gpu_;
    } else {
'''
FIRST = '    // Extensions may edit the uploaded vertex constants;'
LAST = '    FillSurfaceConstants(s, size, c);'
BIND = '    if (last_vsc_gpu_ != binds_.vsc) cl_->SetGraphicsRootConstantBufferView(0, last_vsc_gpu_);'
RECORD = '    binds_.vsc = last_vsc_gpu_;'


def shader_text(local, name, digest):
    seed = (local.parent/'packaging/shader-seed'/name).read_bytes()
    key = seed[48:]
    prefix = b'UC-D3D12-DXBC-1:'
    assert key.startswith(prefix)
    entry = key[len(prefix)+64:]
    marker = b'4:main6:vs_5_0'
    assert entry.startswith(marker)
    length, data = entry[len(marker):].split(b':', 1)
    source = data[:int(length)]
    assert hashlib.sha256(source).hexdigest() == digest, name
    uses = re.findall(rb'\bc\[([^\]]+)\]', source.replace(b'float4 c[192];', b''))
    assert sorted(map(int, uses)) == [58, 59, 104, 105, 106, 107], name
    return source.decode()


def prepare(area):
    local = Path(__file__).resolve().parent
    path = Path(area)/'src/compat/d3d12.cpp'
    source = path.read_text()
    compile_fn = function(source, 'ID3DBlob* D3D12Backend::Compile(')
    assert 'uint64_t profile_seed = Hash(profile, std::strlen(profile));' in compile_fn
    assert 'uint64_t entry_seed = Hash(entry, std::strlen(entry), profile_seed);' in compile_fn
    assert 'hash = Hash(src.data(), src.size(), entry_seed);' in compile_fn
    assert 'Compile(sh.quad ? QuadHlsl(std::move(src)) : src, "main", "vs_5_0", sh.vh)' in source
    method = function(source, 'void D3D12Backend::UploadConstants(')
    if FIELDS not in source:
        anchor = '    uint64_t last_vsc_revision_ = 0;\n'
        source = once(source, anchor, anchor + FIELDS)
        reset = '        last_vsc_gpu_ = 0;\n'
        source = once(source, reset, reset + '        shadow_vsc_gpu_ = 0;\n')
        original = method[method.index(FIRST):method.index(LAST)]
        full = once(original, '    Alloc vc{};\n', '')
        full = ''.join('    ' + line for line in full.splitlines(keepends=True))
        body = SELECT + full + '        vsc_gpu = last_vsc_gpu_;\n    }\n'
        changed = once(method, original, body)
        for line in (BIND, RECORD):
            changed = once(changed, line, line.replace('last_vsc_gpu_', 'vsc_gpu'))
        source = once(source, method, changed)
        method = changed
    invalidate = function(source, 'void D3D12Backend::InvalidateDrawState(')
    assert 'shadow_vsc_gpu_ = 0;' in invalidate and SELECT in method
    # The qualified depth-only program uses only surf in b1 for position.
    # Keep the last complete b1 allocation and its bytes paired. A subsequent
    # ordinary draw still compares all of its own constants against that copy.
    signature = 'GuestExtent size, DrawConstants& c, bool analytic_fog, uint64_t vsc_revision'
    if 'bool depthOnly' not in method:
        assert 'const bool depthOnly = pso != nullptr;' in source
        assert source.count(signature) == 2
        region = method[method.index('    // points: host pixels'):method.index('    if (ext_) InvalidateDrawState();')]
        body = ''.join('    ' + line if line.strip() else line for line in region.splitlines(keepends=True))
        source = once(source, region, '''    // The position-only shadow path consumes only surf from b1.
    if (!depthOnly || !last_dc_gpu_ || std::memcmp(last_dc_.surf, c.surf, sizeof(c.surf))) {
''' + body + '    }\n')
        source = source.replace(signature, signature + ', bool depthOnly')
        args = 'UploadConstants(s, sh, k, stages, size, c, analytic_fog, vsc_revision'
        source = once(source, args + ');', args + ', depthOnly);')
    fixture = (local/'test_xbe_shadow_constants.cpp').read_text()
    for i, seed in enumerate(SEEDS):
        fixture = once(fixture, f'/* VS{i} */', shader_text(local, *seed))
    shader_hash = function(path.with_name('shaders.cpp').read_text(), 'uint64_t Hash(const void*')
    fixture = once(fixture, '/* HASH */', once(shader_hash, 'uint64_t h) {', 'uint64_t h = 1469598103934665603ull) {'))
    fixture = once(fixture, '/* FIELDS */', FIELDS)
    fixture = once(fixture, '/* RESET */', invalidate.replace('D3D12Backend::', ''))
    fixture = once(fixture, '/* UPLOAD */', method[method.index(SELECT):method.index(LAST)])
    for line, key in ((BIND, '/* BIND */'), (RECORD, '/* RECORD */')):
        actual = line.replace('last_vsc_gpu_', 'vsc_gpu')
        assert actual in method
        fixture = once(fixture, key, actual)
    path.with_name('test_shadow_constants.cpp').write_text(fixture)
    path.write_text(source)
