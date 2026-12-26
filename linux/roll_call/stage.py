"""Keep the title's scene, shader and PCM algorithms shared across both hosts."""
from pathlib import Path
import re
import sys


def once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f"Unsupported Roll Call source at {old!r}")
    return text.replace(old, new)


def part(text, start, end):
    begin = text.index(start)
    return text[begin:text.index(end, begin + len(start))]


def vulkan(text):
    text = '#include "roll_call/render.h"\n' + text
    text = once(text, '    struct Frame {\n', '''    struct Frame {
        std::shared_ptr<roll_call::Frame> prototype;
''')
    text = once(text, '    vkCmdBeginRenderPass(Cmd(), &bi, VK_SUBPASS_CONTENTS_INLINE);\n    if (t) BlitFrame(',
                '''    roll_call::Prepare(Cur().prototype, physical_,device_,Cmd(),swapPass_,bbW_,bbH_);
    vkCmdBeginRenderPass(Cmd(), &bi, VK_SUBPASS_CONTENTS_INLINE);
    if (t) BlitFrame(''')
    text = once(text, '    RenderUi(Cmd());', '''    roll_call::Composite(Cur().prototype, Cmd());
    RenderUi(Cmd());''')
    return once(text, '    destroyed_ = true; vkDeviceWaitIdle(device_);',
                '''    destroyed_ = true; vkDeviceWaitIdle(device_);
    for(auto& frame : frames_) frame.prototype.reset();''')


def geometry(code):
    # Reuse camera, BSP order, effects, KFNM interpolation and skinning. The
    # platform operations are expressed in terms of the native pass recorder.
    setup = part(code, "        std::vector<uint32_t> sorted;", "            // Pools need alpha")
    setup += "        }\n"
    setup += part(code, "        if(!map.cine.poses.empty()", "    }\n};")
    scene = part(code, "// Keep recoil and authored", "inline bool Draw(")
    bodies = part(code, "        const auto& d=map.game.deaths;", "        auto free=")
    bodies += '''        if (!posed.empty()) {
            body_buffer.fill(*gpu, posed.data(), posed.size()*sizeof(Vertex));
            pose();
            bind(gpu->actors);
            vertices=&body_buffer;
            constants(0,16,cam,0);
        }
'''
    bodies += part(code, "        for(size_t i=0;i<draws.size();", "    // Only allocate")
    code = code[code.index("inline bool Draw("):]
    draw = part(code, "    const auto feet=map.walker.feet;", "    const auto output=rtv;")
    draw = draw.replace("const bool thermal=", "thermal=")
    draw += part(code, "    auto eye=scripted?", "    const float sky")
    draw += "    begin_pass();\n"
    draw += part(code, "    const auto& events=game.events;", "    D3D12_VERTEX_BUFFER_VIEW vb{gpu")
    draw += "    world();\n"
    draw += part(code, "    gpu->BindPose(list);", "        const auto start=gpu->cinematic")
    draw += "        keys(gpu->cinematic,bytes,movie.frame);\n"
    draw += part(code, "        gpu->scene.Bind", "                const auto start=buffers.motion")
    draw += "                keys(buffers.motion,bytes,clip.first+first);\n"
    draw += part(code, "            }\n            const float fy=142", "    if(thermal)gpu->ApplyPalette")
    draw += "    return true;\n}\n"
    body = "    bool bodies(const Map& map,const float* cam){\n" + bodies
    body += "    bool record(const Map& map,unsigned width,unsigned height){\n" + draw
    body = body.replace("if(!gpu->DrawBodies(list,map,cam,frame,thermal))", "if(!bodies(map,cam))")
    body = body.replace("gpu->BindPose(list);", "pose();").replace("BindPose(list);", "pose();")
    body = body.replace("gpu->BindPose(list,", "pose(").replace(".motion.Get()", ".motion")
    body = body.replace("list->IASetVertexBuffers(0,1,&vb);list->IASetIndexBuffer(&ib);", "world();")
    body = body.replace("list->ClearDepthStencilView(depth,D3D12_CLEAR_FLAG_DEPTH,1,0,0,nullptr);", "clear_depth();")
    body = re.sub(r"([a-zA-Z0-9>\[\]\.-]+)\.Bind\(list,[^;]*\);", r"bind(\1);", body)
    body = re.sub(r"list->SetGraphicsRootShaderResourceView\(1,(?:gpu->)?atlas->GetGPUVirtualAddress\(\)\);",
                  "atlas=&gpu->atlas;", body)
    body = re.sub(r"list->SetPipelineState\((?:gpu->)?([^;]+)\.Get\(\)\);", r"pipeline(gpu->\1);", body)
    body = body.replace("list->SetGraphicsRoot32BitConstants(", "constants(")
    body = body.replace("list->DrawIndexedInstanced(", "indexed(").replace("list->DrawInstanced(", "draw(")
    body = body.replace("UINT", "unsigned")
    if any(token in body for token in ("D3D12", "list->", "GetGPUVirtualAddress", ".Bind(")):
        raise ValueError("Unconverted Roll Call command in Vulkan scene")
    return setup, scene, body


def stage(common, sdk, emit):
    audio = (common / "xbe_roll_call_audio.h").read_text()
    audio = audio.replace("#include <windows.h>\n#include <bcrypt.h>", "#include <openssl/sha.h>")
    audio = audio.replace('#pragma comment(lib, "bcrypt.lib")', '')
    audio = audio.replace(part(audio, "    BCRYPT_ALG_HANDLE", "    constexpr char digits"),
                          '''    std::array<unsigned char,32> hash{};
    if (!SHA256(data.data(),bytes,hash.data())) return false;
''')
    emit("xbe_roll_call_audio.h", audio)
    mixer = (sdk / "audio/sdl_audio.cpp").read_text()
    mixer = once(mixer, "        o->render(o->buf, kFrames);", '''        o->render(o->buf, kFrames);
        roll_call::music::Mix(o->buf,kFrames,kChannels);''')
    emit("sdl_audio.cpp", '#include "xbe_roll_call_audio.h"\n' + mixer)

    code = (common / "xbe_roll_call_render.h").read_text()
    hlsl = part(code, "cbuffer Camera", '\n)";')
    hlsl = hlsl.replace("};\ncbuffer Emitter : register(b1) {", "")
    hlsl = hlsl.replace("};\ncbuffer Atmosphere : register(b2) {", "")
    hlsl += "\nfloat4 Copy(float4 p:SV_Position):SV_Target { return scene.Load(int3(p.xy,0)); }\n"
    emit("rc_hlsl.inc", 'R"rc(' + hlsl + ')rc"\n')
    setup, scene, body = geometry(code)
    emit("rc_setup.inc", setup)
    emit("rc_scene.inc", scene)
    emit("rc_body.inc", body)


if __name__ == "__main__":
    title, sdk_root, dest = map(Path, sys.argv[1:])
    dest.mkdir(exist_ok=True, parents=True)
    stage(title / "src/common", sdk_root, lambda name, data: (dest / name).write_text(data))
