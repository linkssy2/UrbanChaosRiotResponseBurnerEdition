"""Suballocate small guest textures, retiring their slots with the owning frame."""
from pathlib import Path
from prepare_xbe_perf import function, once


def transform(source):
    marker = '#include "xbe_texture_pages.h"'
    if marker in source:
        assert source.count('texture_pages_.Place(') == source.count('texture_pages_.Reclaim(') == 1
        assert source.count('if (!ext_) texture_pages_.Warm(dev_.Get());') == 1
        assert source.count('texture_pages_.TakeCommitted(td, tx.res);') == 1
        return source
    # CreateTexture replacement and ReleaseOldTextures are the only owners
    # that can retire a guest texture. Reaudit any new mutator before reuse.
    assert source.count('textures_.erase(') == 2 and source.count('textures_[') == 1
    assert 'textures_.clear(' not in source
    source = once(source, '#include "xbe_frame_reuse.h"', '#include "xbe_frame_reuse.h"\n' + marker)
    source = once(source, 'struct Tex {\n', 'struct Tex {\n    uc_texture_pages::Pool::Slot page_slot = 0;\n')
    source = once(source, '        std::vector<ComPtr<ID3D12Resource>> garbage;',
                  '        uc_texture_pages::Pool::Retired retired_textures;\n        std::vector<ComPtr<ID3D12Resource>> garbage;')
    # The pool must outlive frames, caches and every resource held by the backend.
    source = once(source, '    struct Frame {', '    uc_texture_pages::Pool texture_pages_;\n    struct Frame {')
    init = function(source, 'bool D3D12Backend::Init(')
    source = once(source, init, once(init, '    Begin();',
                  '    if (!ext_) texture_pages_.Warm(dev_.Get());\n    Begin();'))
    source = once(source, '    if (tx.res) CurrentFrame().garbage.push_back(tx.res);',
                  '''    if (tx.res) CurrentFrame().garbage.push_back(tx.res);
    if (tx.page_slot) CurrentFrame().retired_textures.push_back(tx.page_slot);''')
    body = function(source, 'bool D3D12Backend::CreateTexture(')
    create = '    if (FAILED(dev_->CreateCommittedResource('
    assert body.index('    tx = Tex{};') < body.index(create)
    updated = once(body, create,
                   '''    if (!ext_) tx.page_slot = texture_pages_.Place(dev_.Get(), cl_.Get(), td, tx.res);
    if (!ext_ && !tx.res) texture_pages_.TakeCommitted(td, tx.res);
    if (!tx.res && FAILED(dev_->CreateCommittedResource(''')
    source = once(source, body, updated)
    source = once(source, '            RetireHdUi(it->second);',
                  '''            if (it->second.page_slot) CurrentFrame().retired_textures.push_back(it->second.page_slot);
            RetireHdUi(it->second);''')
    # Charge swept textures to the just-submitted frame, not the next frame
    # whose garbage is about to be cleared. Never reclaim at a mid-frame split.
    source = once(source, '    frame_++;\n    ReleaseOldTextures();\n    ResetFrame();',
                  '    ReleaseOldTextures();\n    frame_++;\n    ResetFrame();')
    reset = function(source, 'void D3D12Backend::ResetFrame(')
    assert reset.index('WaitFence(f.fence)') < reset.index('f.garbage.clear();')
    return once(source, reset, once(reset, '    f.garbage.clear();',
                '    f.garbage.clear();\n    texture_pages_.Reclaim(f.retired_textures);'))


def prepare(area):
    local = Path(__file__).parent
    compat = Path(area)/'src/compat'
    path = compat/'d3d12.cpp'
    result = transform(path.read_text())
    for name in ('xbe_texture_pages.h', 'test_xbe_texture_pages.cpp'):
        (compat/name).write_text((local/name).read_text())
    path.write_text(result)
