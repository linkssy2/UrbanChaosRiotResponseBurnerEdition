"""Give the custom Guide picture one immutable descriptor per fenced GPU frame."""
from pathlib import Path
from prepare_xbe_perf import once, function

MARKER='UC_GUIDE_PICTURE_TEXTURE'
FIELDS='''        Tex guide_picture;
        uint64_t guide_picture_revision = 0;
        bool guide_picture_used = false;
'''
METHOD=r'''
// UC_GUIDE_PICTURE_TEXTURE: ResetFrame waits before this frame's slot can change.
uint64_t D3D12Backend::GuidePicture(const uint8_t* rgba,size_t bytes,uint64_t revision) {
    if (!rgba || bytes != 64u*64u*4u || !revision || !ui_heap_) return 0;
    auto& frame = CurrentFrame();
    // Earlier ImGui commands may already reference this descriptor this frame.
    if (frame.guide_picture_used && frame.guide_picture_revision != revision) return 0;
    if (!frame.guide_picture.res || frame.guide_picture_revision != revision) {
        try {
            std::vector<uint8_t> pixels(rgba,rgba+bytes);
            Tex upload;upload.fmt=DXGI_FORMAT_R8G8B8A8_UNORM;upload.levels=1;
            auto desc=Texture2DDesc(upload.fmt,64,64);
            D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
            if (FAILED(dev_->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
                D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&upload.res)))) return 0;
            UploadTextureLevel(upload,0,0,pixels,64*4);
            auto state=D3D12_RESOURCE_STATE_COPY_DEST;
            Transition(upload.res.Get(),state,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            D3D12_SHADER_RESOURCE_VIEW_DESC view{};
            view.Format=upload.fmt;view.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
            view.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;view.Texture2D.MipLevels=1;
            dev_->CreateShaderResourceView(upload.res.Get(),&view,Cpu(ui_heap_.Get(),1+frame_%kFrames,srv_inc_));
            frame.guide_picture=std::move(upload);frame.guide_picture_revision=revision;
        } catch (const std::bad_alloc&) { return 0; }
    }
    frame.guide_picture_used=true;
    return Gpu(ui_heap_.Get(),1+frame_%kFrames,srv_inc_).ptr;
}
'''
EXPORT='''
uint64_t TrialGuidePictureTexture(const uint8_t* rgba,size_t bytes,uint64_t revision) {
    return gpu::guide_picture_backend ? gpu::guide_picture_backend->GuidePicture(rgba,bytes,revision) : 0;
}
'''
SCOPE='''    struct GuidePictureScope {
        D3D12Backend* previous;
        ~GuidePictureScope(){guide_picture_backend=previous;}
    } guide_picture_scope{guide_picture_backend};
    guide_picture_backend=this;
'''

def changes():
    return [
        ('class D3D12Backend final :', 'class D3D12Backend;\nstatic thread_local D3D12Backend* guide_picture_backend=nullptr;\n\nclass D3D12Backend final :'),
        ('public:\n    bool Init(', 'public:\n    uint64_t GuidePicture(const uint8_t*,size_t,uint64_t);\n    bool Init('),
        ('        uint32_t srv = 0;\n', '        uint32_t srv = 0;\n'+FIELDS),
        ('CreateHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 1, true, ui_heap_);',
         'CreateHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 1+kFrames, true, ui_heap_);'),
        ('    f.draw_batches_remaining = Frame::kDrawBatchLimit;\n', '    f.draw_batches_remaining = Frame::kDrawBatchLimit;\n    f.guide_picture_used=false;\n'),
        ('void D3D12Backend::RenderUi() {', METHOD+'\nvoid D3D12Backend::RenderUi() {'),
        ('    if (app::kGame.ui) app::kGame.ui(fps_);', SCOPE+'    if (app::kGame.ui) app::kGame.ui(fps_);'),
        ('}  // namespace gpu\n', '}  // namespace gpu\n'+EXPORT),
    ]

def undo(source):
    for old,new in reversed(changes()):source=once(source,new,old)
    return source

def transform(source):
    if MARKER in source:
        assert transform(undo(source))==source
        return source
    for old,new in changes():source=once(source,old,new)
    return source

def prepare(area):
    area=Path(area);path=area/'src/compat/d3d12.cpp';source=path.read_text();result=transform(source)
    reset=function(result,'void D3D12Backend::ResetFrame(')
    assert reset.index('WaitFence(f.fence)')<reset.index('f.guide_picture_used=false;')
    if result!=source:path.write_text(result)
    fixture=Path(__file__).with_name('test_xbe_guide_picture_gpu.cpp').read_text()
    fixture=fixture.replace('/* FRAME_PICTURE_FIELDS */',FIELDS)
    methods='\n'.join(function(result,name) for name in ('void CopyLevelRows(', 'void D3D12Backend::UploadTextureLevel(', 'uint64_t D3D12Backend::GuidePicture('))
    fixture=fixture.replace('/* PRODUCTION_PICTURE_METHODS */',methods).replace('/* PRODUCTION_PICTURE_EXPORT */',EXPORT)
    (area/'src/compat/test_guide_picture_gpu.cpp').write_text(fixture)

if __name__=='__main__':prepare(Path(__file__).resolve().parents[1]/'build/xbe-full-integration-20261014')
