"""Stage the optional native Roll Call map renderer after the Guide texture pass."""
from pathlib import Path
from prepare_xbe_perf import once, function
import prepare_xbe_guide_picture as guide

DRAW = '''    if (roll_call::active && !roll_call::render_error) {
        const auto index = swap_->GetCurrentBackBufferIndex();
        const auto target = bb_[index]->GetDesc();
        const auto rtv = Cpu(rtv_heap_.Get(), kRtvCount + index, rtv_inc_);
        roll_call::render_error = !roll_call::Draw(dev_.Get(),cl_.Get(),rtv,
            unsigned(target.Width),target.Height,CurrentFrame().roll_call_scene);
    }
'''


def audio(source):
    edits = [
        ('#include "xbe_audio_output.h"', '#include "xbe_audio_output.h"\n#include "../common/xbe_roll_call_audio.h"'),
        ('            render(b, kFrames);', '            render(b, kFrames);\n            roll_call::music::Mix(b, kFrames, channels);'),
    ]
    if 'roll_call::music::Mix' in source:
        for before, after in reversed(edits):
            source = once(source, after, before)
    for before, after in edits:
        source = once(source, before, after)
    return source


def transform(source):
    # Use the same fenced upload as the Guide, with its own slots so the two
    # textures can be drawn in a single frame without replacing a descriptor.
    method = (guide.METHOD.replace('GuidePicture', 'RollCallMenu').replace('guide_picture', 'rc_menu')
              .replace('UC_GUIDE_PICTURE_TEXTURE', 'UC_ROLL_CALL_TEXTURE')
              .replace('64u*64u*4u', '1024u*1024u*4u').replace('fmt,64,64', 'fmt,1024,1024')
              .replace('pixels,64*4', 'pixels,1024*4').replace('1+frame_%', '1+kFrames+frame_%'))
    export = guide.EXPORT.replace('GuidePicture', 'RollCallMenu')
    declaration = '    uint64_t GuidePicture(const uint8_t*,size_t,uint64_t);'
    heap = '1+kFrames, true, ui_heap_);'
    edits = [
        ('#include <imgui.h>', '#include "../common/xbe_roll_call_render.h"\n#include <imgui.h>'),
        (declaration, declaration+'\n'+declaration.replace('GuidePicture','RollCallMenu')),
        (heap, '1+2*kFrames, true, ui_heap_);'),
        (guide.FIELDS, guide.FIELDS+guide.FIELDS.replace('guide_picture','rc_menu')+
         '        std::shared_ptr<roll_call::Gpu> roll_call_scene;\n'),
        ('    f.guide_picture_used=false;', '    f.guide_picture_used=false;\n    f.rc_menu_used=false;\n    f.roll_call_scene.reset();'),
        (guide.METHOD, guide.METHOD+method),
        (guide.EXPORT, guide.EXPORT+export),
        ('    ImGui::Render();', '    ImGui::Render();\n'+DRAW),
    ]
    if 'roll_call_scene' in source:
        for before, after in reversed(edits):
            source = once(source, after, before)
    for before, after in edits:
        source = once(source, before, after)
    reset = function(source, 'void D3D12Backend::ResetFrame(')
    assert reset.index('WaitFence(f.fence)') < reset.index('f.roll_call_scene.reset()')
    return source


def input_adapter(source):
    # Apply after the normal cursor and keyboard helpers have been staged.
    mouse = '    if(TrialGraphicsMessage(msg,wp,lp))'
    capture = 'bool want=focused()&&gameplay&&!menu_mode&&!TrialGraphicsOpen();'
    edits = [
        (capture,'bool want=focused()&&((gameplay&&!menu_mode&&!TrialGraphicsOpen())||\n'
         '        (roll_call::playing.load()&&!TrialOnlineGuideOpen()));'),
        (mouse,'''    // The modal UI consumes WM_INPUT. Read relative look here first so
    // captured deltas cannot leak into the retail player's action bindings.
    if(msg==WM_INPUT&&roll_call::playing.load()&&captured&&focused()&&!TrialOnlineGuideOpen()){
        RAWINPUT raw{};UINT size=sizeof(raw);
        if(GetRawInputData((HRAWINPUT)lp,RID_INPUT,&raw,&size,sizeof(RAWINPUTHEADER))==sizeof(raw)&&
           raw.header.dwType==RIM_TYPEMOUSE&&!(raw.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)){
            if(raw.data.mouse.lLastX||raw.data.mouse.lLastY)xbox_KeyboardNoteInput();
            roll_call::mouse_x.fetch_add(raw.data.mouse.lLastX);
            roll_call::mouse_y.fetch_add(raw.data.mouse.lLastY);
        }
    }
'''+mouse),
    ]
    if 'roll_call::mouse_x.fetch_add' in source:
        for before,after in reversed(edits):
            source=once(source,after,before)
    for before,after in edits:
        source=once(source,before,after)
    return source


def prepare(area):
    pad = Path(area)/'src/common/xbe_trial_menu_input.cpp'
    pad.write_text(input_adapter(pad.read_text()))
    renderer = Path(area)/'src/compat/d3d12.cpp'
    original = renderer.read_text()
    updated = transform(original)
    if updated != original:
        renderer.write_text(updated)
