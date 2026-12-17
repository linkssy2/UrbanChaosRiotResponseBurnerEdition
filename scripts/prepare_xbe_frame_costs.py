"""Reuse fog/readback resources and keep geometry snapshots in frame-owned uploads."""
from pathlib import Path
from prepare_xbe_perf import once, function

def upload_address(source):
    # The primary upload is created once per frame slot and never replaced.
    # Spill pages and transient buffers still use their own resource addresses.
    if 'f.upload_base + o' in source:
        assert 'f.upload_base = f.upload->GetGPUVirtualAddress();' in source
        return source
    member = '        uint8_t* map = nullptr;'
    mapped = '        f.upload->Map(0, nullptr, reinterpret_cast<void**>(&f.map));'
    source = once(source, member, member + '\n        D3D12_GPU_VIRTUAL_ADDRESS upload_base = 0;')
    source = once(source, mapped, mapped + '\n        f.upload_base = f.upload->GetGPUVirtualAddress();')
    return once(source, 'f.upload->GetGPUVirtualAddress() + o', 'f.upload_base + o')

def transform(source):
    if '#include "xbe_frame_reuse.h"' in source:
        return source
    source = upload_address(source)
    source=once(source,'#include "core/diag.h"','#include "core/diag.h"\n#include "xbe_frame_reuse.h"')
    source=once(source,'    Alloc Upload(uint64_t size, uint64_t align = 256);',
        '''    uc_frame_reuse::Qualification<PixelKey> fog_qualification_;
    ComPtr<ID3D12Resource> sync_readback_;
    uint64_t sync_readback_bytes_=0;
    Alloc Upload(uint64_t size, uint64_t align = 256);''')
    source=once(source,'    if (smooth_tone) {\n        auto check=PixelHlsl(pk);\n        smooth_tone=SmoothToneShader(check);',
        '''    unsigned fog_bits=0;
    if(smooth_tone || analytic_fog)fog_bits=fog_qualification_.Get(sh.pkey,pk,[&]{
        auto original=PixelHlsl(pk),check=original;
        unsigned bits=SmoothToneShader(check)?1u:0u;
        check=std::move(original);
        return bits|(AnalyticFogShader(check)?2u:0u);
    });
    if (smooth_tone) {
        smooth_tone=(fog_bits&1)!=0;''')
    source=once(source,'        auto check=PixelHlsl(pk);analytic_fog=AnalyticFogShader(check);',
        '        analytic_fog=(fog_bits&2)!=0;')
    # Keep direct snapshots; the former geometry cache had no useful reuse.
    source=once(source,'        Alloc ib = Upload(ibytes, 4);',
        '        Alloc ib = Upload(ibytes, 16);')
    old=function(source,'bool D3D12Backend::ReadBack(')
    new=once(old,'    ComPtr<ID3D12Resource> rb;', '    // Previous synchronous readback completed before this buffer can be reused.\n    auto& rb=sync_readback_;')
    new=once(new,'''    if (FAILED(dev_->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                             IID_PPV_ARGS(&rb)))) {
        return false;
    }''', '''    if(!rb || bytes>sync_readback_bytes_) {
        ComPtr<ID3D12Resource> replacement;
        if(FAILED(dev_->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&bd,
            D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&replacement))))return false;
        rb=std::move(replacement);sync_readback_bytes_=bytes;
    }''')
    new=once(new,'    rb->Map(0, nullptr, reinterpret_cast<void**>(&p));',
        '    D3D12_RANGE range{0,SIZE_T(bytes)};\n    if(FAILED(rb->Map(0,&range,reinterpret_cast<void**>(&p))))return false;')
    new=once(new,'    rb->Unmap(0, nullptr);', '    D3D12_RANGE written{0,0};\n    rb->Unmap(0,&written);')
    return once(source,old,new)

def prepare(area):
    area=Path(area); path=area/'src/compat/d3d12.cpp'
    source=transform(path.read_text());assert transform(source)==source
    source=texture_size_scope(source);assert texture_size_scope(source)==source
    source=retire_palette_hash_reuse(palette_initialization(source));assert retire_palette_hash_reuse(palette_initialization(source))==source
    source=texture_dimensions(source);assert texture_dimensions(source)==source
    source=texture_target_eligibility(source);assert texture_target_eligibility(source)==source
    source=descriptor_lifetime(source);assert descriptor_lifetime(source)==source
    source=upload_spill(source);assert upload_spill(source)==source
    source=sync_pixels(source);assert sync_pixels(source)==source
    path.write_text(source)
    local=Path(__file__).parent
    for name in ('xbe_frame_reuse.h','xbe_upload_spill.h','test_xbe_frame_reuse.cpp'):
        (area/'src/compat'/name).write_text((local/name).read_text())
    fixture=(local/'test_xbe_readback_reuse.cpp').read_text()
    fixture=once(fixture,'/* READBACK_IMPLEMENTATION */',function(source,'bool D3D12Backend::ReadBack('))
    (area/'src/compat/test_xbe_readback_reuse.cpp').write_text(fixture)
    fixture=(local/'test_xbe_sync_pixels.inc').read_text()
    original=undo_sync_pixels(source)
    assert sync_pixels(original)==source
    for label,value in [('BEFORE',original),('AFTER',source)]:
        body=function(value,'void D3D12Backend::Sync(')
        fixture=once(fixture,'/* SYNC_'+label+' */',body)
    fixture=once(fixture,'/* SNAPSHOT_CONSUMERS */','\n\n'.join(function(source,name) for name in (
        'uint64_t MemSig(', 'bool Changed(', 'std::vector<uint8_t> LatchCpuChanges(')))
    shaders=(area/'src/compat/shaders.cpp').read_text()
    fixture=once(fixture,'/* HASH_IMPLEMENTATION */',function(shaders,'uint64_t Hash('))
    (area/'src/compat/test_xbe_sync_pixels.inc').write_text(fixture)
    fixture=(local/'test_xbe_descriptor_lifetime.cpp').read_text()
    fixture=once(fixture,'/* DESCRIPTOR_IMPLEMENTATION */','\n'.join(function(source,name) for name in (
        'void D3D12Backend::RenewDescriptorHeap(', 'uint32_t D3D12Backend::AllocSrvSlots(')))
    (area/'src/compat/test_xbe_descriptor_lifetime.cpp').write_text(fixture)
    (area/'src/compat/test_xbe_palette_init.cpp').write_text(palette_fixture(source))
    (area/'src/compat/test_xbe_texture_constants.cpp').write_text(texture_dimension_fixture(source))
    name='test_xbe_texture_constants_model.inc'
    (area/'src/compat'/name).write_text((local/name).read_text())

SYNC_PIXELS_OLD='''    std::vector<uint8_t> px;
    if (!ReadBack(src.res, t.gw, t.gh, px)) return;'''
SYNC_PIXELS_NEW='''    // ReadBack leaves the previous snapshot intact on failure; reuse its allocation.
    if (!ReadBack(src.res, t.gw, t.gh, t.read)) return;'''
SYNC_PIXELS_ROW='&px[size_t(y) * t.gw * 4]'
SYNC_PIXELS_REUSED_ROW='&t.read[size_t(y) * t.gw * 4]'
SYNC_PIXELS_MOVE='    t.read = std::move(px);\n'

def sync_pixels(source):
    old=function(source,'void D3D12Backend::Sync(')
    # Sync is serialized on the render worker. Its Flush only submits/waits and
    # delivers query reports; no callbacks inspect this snapshot during ReadBack.
    reader=function(source,'bool D3D12Backend::ReadBack(')
    resize=reader.index('    out.resize(')
    assert 'return false' not in reader[resize:]
    assert 'out.' not in reader[:resize] and '&out[' not in reader[:resize]
    if SYNC_PIXELS_NEW in old:
        assert old.count(SYNC_PIXELS_NEW)==old.count(SYNC_PIXELS_REUSED_ROW)==1
        assert SYNC_PIXELS_MOVE not in old and SYNC_PIXELS_OLD not in old
        return source
    new=once(old,SYNC_PIXELS_OLD,SYNC_PIXELS_NEW)
    new=once(new,SYNC_PIXELS_ROW,SYNC_PIXELS_REUSED_ROW)
    return once(source,old,once(new,SYNC_PIXELS_MOVE,''))

def undo_sync_pixels(source):
    old=function(source,'void D3D12Backend::Sync(')
    new=once(old,SYNC_PIXELS_NEW,SYNC_PIXELS_OLD)
    new=once(new,SYNC_PIXELS_REUSED_ROW,SYNC_PIXELS_ROW)
    new=once(new,'    t.drawn = false;',SYNC_PIXELS_MOVE+'    t.drawn = false;')
    return once(source,old,new)

DIMENSION_FIELD='    // Authored dimensions remain valid even when host binding fails.\n    uint32_t width[4], height[4];'
DIMENSION_DECL='    void FillTexelConstants(int i, const TextureDesc& d, const DrawTextures& stages, DrawConstants& c);'
DIMENSION_NEW_DECL=DIMENSION_DECL.replace('const TextureDesc& d,','uint32_t width, uint32_t height,')
DIMENSION_DESCRIBE='    if (!s.textures[size_t(stage)] || !Describe(s.textures[size_t(stage)], d)) return nullptr;'
DIMENSION_READ='''        TextureDesc d;
        if (s.textures[size_t(i)] && Describe(s.textures[size_t(i)], d)) FillTexelConstants(i, d, stages, c);'''
DIMENSION_REUSE='''        uint32_t width = stages.width[i], height = stages.height[i];
        // Extensions may mutate guest headers between binding and constants.
        if (ext_) {
            TextureDesc d;
            width = 0;
            if (s.textures[size_t(i)] && Describe(s.textures[size_t(i)], d)) {
                width = d.width; height = d.height;
            }
        }
        if (width) FillTexelConstants(i, width, height, stages, c);'''

def texture_dimensions(source):
    if DIMENSION_FIELD in source:
        assert source.count(DIMENSION_FIELD)==source.count(DIMENSION_REUSE)==1
        assert source.count(DIMENSION_NEW_DECL)==1
        return source
    import re
    source=once(source,'    ID3D12Resource* res[4];','    ID3D12Resource* res[4];\n'+DIMENSION_FIELD)
    source=once(source,DIMENSION_DECL,DIMENSION_NEW_DECL)
    old=function(source,'ID3D12Resource* D3D12Backend::BindTexture(')
    new=once(old,'    info = {};','    info = {};\n    stages.width[stage] = stages.height[stage] = 0;')
    new=once(new,DIMENSION_DESCRIBE,DIMENSION_DESCRIBE+'\n    stages.width[stage] = d.width;\n    stages.height[stage] = d.height;')
    source=once(source,old,new)
    old=function(source,'void D3D12Backend::FillTexelConstants(')
    assert set(re.findall(r'\bd\.(\w+)',old))=={'width','height'}
    new=old.replace('const TextureDesc& d,','uint32_t width, uint32_t height,').replace('d.width','width').replace('d.height','height')
    source=once(source,old,new)
    return once(source,DIMENSION_READ,DIMENSION_REUSE)

def texture_dimension_fixture(source):
    import re
    original=once(source,'\n'+DIMENSION_FIELD,'')
    original=once(original,DIMENSION_NEW_DECL,DIMENSION_DECL)
    original=once(original,'\n    stages.width[stage] = stages.height[stage] = 0;','')
    original=once(original,'\n    stages.width[stage] = d.width;\n    stages.height[stage] = d.height;','')
    original=once(original,DIMENSION_REUSE,DIMENSION_READ)
    old=function(original,'void D3D12Backend::FillTexelConstants(')
    new=once(old,'uint32_t width, uint32_t height,','const TextureDesc& d,')
    new=re.sub(r'\bwidth\b','d.width',new)
    new=re.sub(r'\bheight\b','d.height',new)
    original=once(original,old,new)
    assert texture_dimensions(original)==source
    fixture=Path(__file__).with_name('test_xbe_texture_constants.cpp').read_text()
    lookup_before=undo_texture_target_eligibility(source)
    assert texture_target_eligibility(lookup_before)==source
    for label,value in [('BEFORE',original),('AFTER',source),('LOOKUP_BEFORE',lookup_before)]:
        bodies='\n\n'.join(function(value,name) for name in (
            'ID3D12Resource* D3D12Backend::BindTexture(',
            'void D3D12Backend::FillTexelConstants(',
            'void D3D12Backend::FillTextureConstants('))
        fixture=once(fixture,'/* '+label+' */',bodies)
    return fixture

TARGET_LOOKUP_OLD='''    auto tit = targets_.find(SizedTargetKey(d.data, fi.depth, d.width, d.height) | alt);
    if (tit != targets_.end() && !d.cube && d.depth == 1 && !fi.compressed) {
        return BindTargetTexture(s, stage, d, tit->second, box, stages);
    }'''
TARGET_LOOKUP_NEW='''    // Cubes, volumes and compressed textures cannot use a rendered target.
    if (!d.cube && d.depth == 1 && !fi.compressed) {
        auto tit = targets_.find(SizedTargetKey(d.data, fi.depth, d.width, d.height) | alt);
        if (tit != targets_.end())
            return BindTargetTexture(s, stage, d, tit->second, box, stages);
    }'''

def texture_target_eligibility(source):
    old=function(source,'ID3D12Resource* D3D12Backend::BindTexture(')
    if TARGET_LOOKUP_NEW in old:
        assert old.count(TARGET_LOOKUP_NEW)==1 and TARGET_LOOKUP_OLD not in old
        return source
    # Only move the non-mutating map search. Extension callbacks, guest reads,
    # the separate depth-colour alias search and content checks keep their order.
    return once(source,old,once(old,TARGET_LOOKUP_OLD,TARGET_LOOKUP_NEW))

def undo_texture_target_eligibility(source):
    old=function(source,'ID3D12Resource* D3D12Backend::BindTexture(')
    return once(source,old,once(old,TARGET_LOOKUP_NEW,TARGET_LOOKUP_OLD))

def texture_size_scope(source):
    old=function(source,'ID3D12Resource* D3D12Backend::BindGuestTexture(')
    marker='        // Mip sizes are needed only when checking texture contents.\n'
    declaration='    uint32_t total = TotalSize(d);\n'
    gate='    if (tx.frame != presents_ + 1 || !same || tx.palette != palette.hash) {\n'
    scoped=gate+marker+'    '+declaration
    if marker in old:
        assert old.count(scoped)==1 and old.count('TotalSize(d)')==1
        return source
    assert old.count(declaration)==1 and old.count(gate)==1
    # All consumers already belong to this block; retain the existing frame,
    # layout and palette invalidation checks and the same size calculation.
    new=once(old,declaration,'')
    new=once(new,gate,scoped)
    return once(source,old,new)

def palette_initialization(source):
    declaration='    uint32_t colours[256] = {};'
    lazy='    uint32_t colours[256]; // initialized only for a bound P8 palette'
    gate='    if (d.format != kFmtP8 || !s.palettes[size_t(stage)]) return;'
    clear='    std::memset(palette.colours, 0, sizeof(palette.colours));'
    old=function(source,'void ReadStagePalette(')
    # The unused array is never passed to the decoder without a palette address.
    assert 'palette.va ? palette.colours : nullptr' in source
    if lazy in source:
        assert source.count(lazy)==1 and old.count(gate+'\n'+clear)==1
        return source
    source=once(source,"// a P8 texture's palette: its colours, their address (part of the texture's key) and their hash, all 0 without one",
        "// Bound P8 colours; the address and hash stay zero when no palette is used.")
    source=once(source,declaration,lazy)
    return once(source,old,once(old,gate,gate+'\n'+clear))

_PALETTE_HASH = '    palette.hash = Hash(palette.colours, sizeof(palette.colours));'
_PALETTE_REUSE = """    // Compare every byte: palettes may change between draws in the same frame.
    struct CachedPalette { uint32_t colours[256]{}; uint64_t hash=0; bool valid=false; };
    static thread_local CachedPalette previous[4];
    auto& cached = previous[size_t(stage)];
    if (cached.valid && !std::memcmp(cached.colours, palette.colours, sizeof(palette.colours))) {
        palette.hash = cached.hash;
    } else {
        palette.hash = Hash(palette.colours, sizeof(palette.colours));
        std::memcpy(cached.colours, palette.colours, sizeof(palette.colours));
        cached.hash = palette.hash;
        cached.valid = true;
    }"""


def retire_palette_hash_reuse(source):
    # Remove the unproven cache from previously prepared trees before release.
    if _PALETTE_REUSE in source:
        source=once(source,_PALETTE_REUSE,_PALETTE_HASH)
    reader=function(source,'void ReadStagePalette(')
    assert reader.count(_PALETTE_HASH)==1 and 'CachedPalette' not in reader
    return source


def palette_fixture(source):
    start=source.index('struct StagePalette {')
    declaration=source[start:source.index('\n};',start)+3]
    reader=function(source,'void ReadStagePalette(')
    lazy='    uint32_t colours[256]; // initialized only for a bound P8 palette'
    clear='    std::memset(palette.colours, 0, sizeof(palette.colours));\n'
    original=once(declaration,lazy,'    uint32_t colours[256] = {};')+'\n'+once(reader,clear,'')
    fixture=Path(__file__).with_name('test_xbe_palette_init.cpp').read_text()
    fixture=once(fixture,'/* ORIGINAL_PALETTE */',original)
    return once(fixture,'/* PRODUCTION_PALETTE */',declaration+'\n'+reader)

def descriptor_lifetime(source):
    if 'void D3D12Backend::RenewDescriptorHeap(' in source:return source
    source=once(source,'#include "xbe_frame_reuse.h"','#include "xbe_frame_reuse.h"\n#include <new>')
    source=once(source,'        std::vector<ComPtr<ID3D12Resource>> garbage;',
        '        std::vector<ComPtr<ID3D12Resource>> garbage;\n        std::vector<ComPtr<ID3D12DescriptorHeap>> retired_heaps;')
    assert source.count('f.garbage.clear();')==2
    source=source.replace('f.garbage.clear();','f.garbage.clear();\n        f.retired_heaps.clear();')
    source=once(source,'    uint32_t AllocSrvSlots(uint32_t n);',
        '    void RenewDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE type);\n    uint32_t AllocSrvSlots(uint32_t n);')
    source=once(source,'uint32_t D3D12Backend::AllocSrvSlots(uint32_t n) {', '''// Retire with this frame's fence, which also covers all earlier queue submissions.
void D3D12Backend::RenewDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE type) {
    const bool sampler=type==D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER;
    auto& heap=sampler?smp_heap_:srv_heap_;
    ComPtr<ID3D12DescriptorHeap> replacement;
    CreateHeap(type,sampler?kSamplerCount:kSrvCount,true,replacement);
    if(!replacement)throw std::bad_alloc();
    CurrentFrame().retired_heaps.push_back(heap);
    heap=std::move(replacement);
    ID3D12DescriptorHeap* heaps[]={srv_heap_.Get(),smp_heap_.Get()};
    cl_->SetDescriptorHeaps(2,heaps);
}

uint32_t D3D12Backend::AllocSrvSlots(uint32_t n) {''')
    source=once(source,'        LOG_FIRST(4, "d3d12: descriptor ring wrapped within a frame");',
        '        RenewDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);')
    for name in ('uint32_t D3D12Backend::EnsureBlitSamplers(', 'uint32_t D3D12Backend::EnsureStageSamplers('):
        old=function(source,name)
        new=once(old,'samplers_.clear();','RenewDescriptorHeap(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);\n        samplers_.clear();')
        source=once(source,old,new)
    # Changing either heap invalidates descriptor tables: set both after allocation.
    for name, table, allocation in (
        ('void D3D12Backend::DrawFullScreen(',
         '    cl_->SetGraphicsRootDescriptorTable(2, Gpu(srv_heap_.Get(), srv_slot, srv_inc_));',
         '    uint32_t si = sampler_slot ? *sampler_slot : EnsureBlitSamplers();'),
        ('void D3D12Backend::SetTextureViewsAndSamplers(',
         '    cl_->SetGraphicsRootDescriptorTable(2, Gpu(srv_heap_.Get(), slot, srv_inc_));',
         '    uint32_t samplers = EnsureStageSamplers(s, stages, UnitTexcoords(s, a));')):
        old=function(source,name)
        new=once(old,table+'\n','')
        new=once(new,allocation,allocation+'\n'+table)
        source=once(source,old,new)
    return source

def upload_spill(source):
    if '#include "xbe_upload_spill.h"' in source:return source
    source=once(source,'#include "xbe_frame_reuse.h"','#include "xbe_frame_reuse.h"\n#include "xbe_upload_spill.h"')
    source=once(source,'        uint64_t used = 0;', '''        uint64_t used = 0;
        uc_frame_reuse::UploadSpill spill;
        std::array<ComPtr<ID3D12Resource>,uc_frame_reuse::UploadSpill::page_count> spill_resources;
        std::array<uint8_t*,uc_frame_reuse::UploadSpill::page_count> spill_maps{};''')
    assert source.count('f.used = 0;')==2
    source=source.replace('f.used = 0;','f.used = 0;\n    f.spill.Reset();')
    source=once(source,'    if (CurrentFrame().used > kUploadSize - kUploadReserve) Submit(true);',
        '    if (CurrentFrame().spill.Exhausted()) Submit(true);')
    source=once(source,'    // past the ring every upload is a buffer of its own: seconds lost on a frame that draws a whole level once',
        '    // Reclaim only after bounded spill pages overflow; never reset uploads during a draw.')
    old=function(source,'D3D12Backend::Alloc D3D12Backend::Upload(')
    at=old.index('    // too big for the ring:')
    new=old[:at]+'''    g_perf.overflow++;
    auto range=f.spill.Get(size,align);
    const bool retained=range.page<uc_frame_reuse::UploadSpill::page_count;
    ComPtr<ID3D12Resource> temporary;
    auto& resource=retained?f.spill_resources[range.page]:temporary;
    uint8_t* map=retained?f.spill_maps[range.page]:nullptr;
    if(!resource){
        const uint64_t bytes=retained?uc_frame_reuse::UploadSpill::page_bytes:((size+65535)&~uint64_t(65535));
        D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_UPLOAD};auto bd=BufferDesc(bytes);
        ComPtr<ID3D12Resource> replacement;
        if(FAILED(dev_->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&bd,
            D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&replacement))))throw std::bad_alloc();
        D3D12_RANGE read{0,0};
        if(FAILED(replacement->Map(0,&read,reinterpret_cast<void**>(&map))))throw std::bad_alloc();
        resource=std::move(replacement);
        if(retained)f.spill_maps[range.page]=map;
        else f.garbage.push_back(resource);
    }
    return {resource.Get(),range.offset,map+range.offset,resource->GetGPUVirtualAddress()+range.offset};
}'''
    return once(source,old,new)


TARGET_CURRENT_LOOKUP_OLD = '    Target* rt = FindTarget(s.rt, false);'
TARGET_CURRENT_LOOKUP_NEW = '''    // The draw owns these target entries throughout texture binding. Keep the
    // header size check: the existing producer ring does not prove immutable
    // headers under an arbitrarily large frame. Extensions retain the old path.
    Target* rt = nullptr;
    if (ext_) rt = FindTarget(s.rt, false);
    else if (s.rt.header && draw_rt_ &&
             draw_rt_->data == mem::VirtualFromPhysical(s.rt.data)) {
        uint32_t gw = 0, gh = 0;
        SurfaceSize(s.rt, gw, gh);
        if (draw_rt_->gw == gw && draw_rt_->gh == gh) rt = draw_rt_;
    }'''


def target_lookup(source):
    body = function(source, 'ID3D12Resource* D3D12Backend::BindTargetTexture(')
    if TARGET_CURRENT_LOOKUP_NEW in body:
        assert body.count(TARGET_CURRENT_LOOKUP_NEW) == 1 and TARGET_CURRENT_LOOKUP_OLD not in body
        return source
    draw = function(source, 'void D3D12Backend::Draw(')
    stage = function(source, 'bool D3D12Backend::BindStageTexturesAndTargets(')
    assert draw.index('if (!BindTargets(s)) return;') < draw.index('BindStageTexturesAndTargets(s, stages)')
    assert stage.index('draw_rt_ = bound_rt_;') < stage.index('BindTexture(s, i, stages)') < stage.index('return BindTargets(s);')
    # Retain the original resource-state restore and the current-frame stamp.
    assert source.count('frame_++;') == 1
    assert 'frame_++;' in function(source, 'void D3D12Backend::Present(')
    for name in ('void D3D12Backend::Submit(', 'void D3D12Backend::Flush('):
        assert 'frame_' not in function(source, name)
    assert 'target_used_[slot.data] = frame_;' in function(source, 'Target* D3D12Backend::FindTarget(')
    assert 'target_used_[slot.data] = frame_;' in function(source, 'Target* D3D12Backend::EnsureTarget(')
    return once(source, body, once(body, TARGET_CURRENT_LOOKUP_OLD, TARGET_CURRENT_LOOKUP_NEW))


# XboxXBERecomp 0fd0044: skip repeated current-frame ownership stamps.
# Surface addresses are page aligned. Recheck both fields on a hash hit.
# The owning map survives target replacement and has no erase or clear path.
STAMP = """    struct TargetStamp { uint64_t frame; uint32_t data; bool valid; };
    TargetStamp recent_targets_[32]{};
    void MarkTargetUsed(uint32_t data) {
        auto& last = recent_targets_[((data >> 12) ^ (data >> 17)) & 31];
        if (last.valid && last.frame == frame_ && last.data == data) return;
        target_used_[data] = frame_;
        last = {frame_, data, true};
    }"""


def target_stamps(source):
    if STAMP in source:
        return source
    assert source.count('target_used_') == 6  # declaration, three stores, find/end
    assert source.count('target_used_[slot.data] = frame_;') == 2
    marker = '    std::unordered_map<uint32_t, uint64_t> target_used_;'
    source = once(source, marker, STAMP + '\n' + marker)
    return source.replace('target_used_[slot.data] = frame_;', 'MarkTargetUsed(slot.data);')


def reuse_bound_target(source, *, restore=False):
    # Use the same address and header snapshot for both fast hits and misses.
    # ReleaseTarget and the backend reset clear bound pointers before reuse.
    lookup = function(source, 'Target* D3D12Backend::FindTarget(')
    if ('Target* bound = depth ? bound_ds_ : bound_rt_;' in lookup) != restore:
        return source
    slot = function(source, 'D3D12Backend::TargetSlot D3D12Backend::FindTargetSlot(')
    snapshot = slot[slot.index('    TargetSlot slot;'):slot.index('    return slot;')]
    key = '    slot.key = SizedTargetKey(slot.data, depth, slot.gw, slot.gh) | alt;'
    fast = '''    Target* bound = depth ? bound_ds_ : bound_rt_;
    if (!ext_ && bound && bound->data == slot.data && bound->gw == slot.gw && bound->gh == slot.gh) {
        MarkTargetUsed(slot.data);
        return bound;
    }
'''
    snapshot = once(snapshot, key, fast + key)
    original = '    TargetSlot slot = FindTargetSlot(s, depth, alt);\n'
    old, new = (snapshot, original) if restore else (original, snapshot)
    return once(source, lookup, once(lookup, old, new))


def target_lookup_fixture(source, texture, memory):
    original = once(source, TARGET_CURRENT_LOOKUP_NEW, TARGET_CURRENT_LOOKUP_OLD)
    assert target_lookup(original) == source
    names = (
        'uint64_t D3D12Backend::SizedTargetKey(',
        'D3D12Backend::TargetSlot D3D12Backend::FindTargetSlot(',
        'Target* D3D12Backend::FindTarget(', 'Target* D3D12Backend::EnsureTarget(',
        'Target* D3D12Backend::EnsurePairedTarget(', 'bool D3D12Backend::BindTargets(',
        'ID3D12Resource* D3D12Backend::BindTexture(',
        'bool D3D12Backend::BindStageTexturesAndTargets(',
    )
    shared = 'namespace mem {\n' + function(memory, 'uint32_t VirtualFromPhysical(') + '\n}\n'
    shared += function(texture, 'void SurfaceSize(') + '\n'
    shared += function(source, 'uint64_t TargetMapKey(').splitlines()[0] + '\n'
    shared += '\n\n'.join(function(source, name) for name in names)
    text = Path(__file__).with_name('test_xbe_target_lookup.cpp').read_text()
    unchecked = once(source, TARGET_CURRENT_LOOKUP_NEW, '    Target* rt = ext_ ? FindTarget(s.rt, false) : draw_rt_;')
    for label, value in [('BEFORE', original), ('AFTER', source), ('UNCHECKED', unchecked)]:
        body = function(value, 'ID3D12Resource* D3D12Backend::BindTargetTexture(')
        code = shared
        if label != 'BEFORE':
            code = code.replace('target_used_[slot.data] = frame_;', 'MarkTargetUsed(slot.data);')
        if label == 'AFTER':
            code = reuse_bound_target(code)
        text = once(text, '/* ' + label + ' */', code + '\n' + body)
    return text


def initialize_copy_locations(source):
    # Select the correct union member even for mip zero. Footprint copies
    # fill in their layout immediately afterwards. Keep the dynamic mip.
    import re
    pattern = r'(D3D12_TEXTURE_COPY_LOCATION \w+)\{([^,{}\n]+),\s*(D3D12_TEXTURE_COPY_TYPE_(SUBRESOURCE_INDEX|PLACED_FOOTPRINT))\};'
    def initialize(match):
        name, resource, tag, kind = match.groups()
        member = 'SubresourceIndex' if kind == 'SUBRESOURCE_INDEX' else 'PlacedFootprint'
        return f'{name}{{.pResource = {resource}, .Type = {tag}, .{member} = {{}}}};'
    source = re.sub(pattern, initialize, source)
    assert source.count('D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, .SubresourceIndex = {}') == 8
    assert source.count('D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, .PlacedFootprint = {}') == 6
    return source


def finalize_target_lookup(sdk, area):
    local = Path(__file__).parent
    compat = Path(area)/'src/compat'
    path = compat/'d3d12.cpp'
    source = reuse_bound_target(path.read_text(), restore=True)
    if STAMP in source:
        source = once(source, STAMP + "\n", "").replace("MarkTargetUsed(slot.data);", "target_used_[slot.data] = frame_;")
    source = target_lookup(source)
    assert target_lookup(source) == source
    witness = target_lookup_fixture(source, (compat/'texture.cpp').read_text(),
                      (Path(sdk)/'runtime/kernel/memory.cpp').read_text())
    path.write_text(initialize_copy_locations(reuse_bound_target(target_stamps(source))))
    (compat/'test_xbe_target_lookup.cpp').write_text(witness)
    name = 'test_xbe_target_lookup_model.inc'
    (compat/name).write_text(once((local/name).read_text(), '    /* TARGET_STAMP */', STAMP))
