"""Apply host-only substitutions to private build copies. Leave the shared translation intact."""
import sys
from pathlib import Path
from roll_call import stage as rc
from roll_call.ui import stage as rc_ui
from guide import stage as guide
from art import stage as art

sdk, title, stage = map(Path, sys.argv[1:])
common = title / "src/common"
compat = title / "src/compat"
stage.mkdir(exist_ok=True)


def emit(name, data):
    data = art.host(name, data, compat)
    if name == "vulkan.cpp":
        data = guide.vulkan(rc.vulkan(rc_ui.vulkan(vulkan_blur(presentation(data)))))
        # Urban Chaos polls visibility inside a frame. Waiting for the next
        # Present to retire a completed query deadlocks the loading screen.
        data = data.replace("void VulkanBackend::Flush() { Submit(true); }",
                            "void VulkanBackend::Flush() { Submit(true); if(visAsync_) DeliverVisReports(); }")
    out = stage / name
    out.parent.mkdir(parents=True, exist_ok=True)
    if not out.exists() or out.read_text() != data:
        out.write_text(data)


def change(text, start, end, replacement):
    i = text.index(start)
    return text[:i] + replacement + text[text.index(end, i + len(start)):]


def presentation(code):
    # BC blocks pad the bytes returned by DecodeLevel. The Vulkan destination
    # and copy extent stay in texels, even at the 2x2 and 1x1 ends of a chain.
    code = art.once(code, "    if (fi.compressed && ((w & 3) || (h & 3))) { w = (w + 3) & ~3u; h = (h + 3) & ~3u; tx.levels = 1; }\n", "")
    code = art.once(code, "        if (fi.compressed) { lw = (lw + 3) & ~3u; lh = (lh + 3) & ~3u; }\n", "")
    # The game's own projection hook already knows the camera aspect, including
    # 16:10 displays. Carry the scanout scale through the render queue per frame.
    code = '#include "xbe_graphics_settings.h"\n#include "input/input.h"\n' + code
    code = code.replace("    ImGui_ImplSDL3_NewFrame();", "    ImGui_ImplSDL3_NewFrame();\n    TrialInputUi();")
    code = change(code, "float PresentSrcAspect() {", "\n}",
                  "float PresentSrcAspect() { return trial_graphics::AspectRatio();")
    code = code.replace("float picture = app::Widescreen() ? 16.0f / 9.0f : 4.0f / 3.0f;",
                        "float picture = trial_graphics::AspectRatio();")
    code = code.replace("BlitFrame(Target& t, ", "BlitFrame(const Surface& front, Target& t, ")
    code = code.replace("if (t) BlitFrame(*t,", "if (t) BlitFrame(front, *t,")
    code = code.replace("float uv[4] = {0, v0, 1, dv};", "float uv[4] = {0, v0, front.present_x, dv * front.present_y};")
    # Publish discrete modes. A GPU can support four samples without supporting two.
    code = code.replace("if (uint32_t want = app::Get().msaa; want > 1) {", "{")
    code = change(code, "        uint32_t n = 1; while (n * 2 <= std::min(want", "    const bool taauWanted", """
        uint32_t modes = 1u << 1;
        for (uint32_t n : {2u,4u}) if (ok & n) modes |= 1u << n;
        trial_graphics::PublishMsaaSupport(modes);
        msaa_ = trial_graphics::MsaaSamples();
    }
""")
    code = code.replace("    if (std::fabs(want - scale_) >",
                        "    const auto samples = trial_graphics::MsaaSamples();\n"
                        "    if (samples != msaa_ || std::fabs(want - scale_) >")
    return code.replace("targets_.clear(); scale_ = want;", "targets_.clear(); msaa_ = samples; scale_ = want;")


def vulkan_blur(code):
    # Reuse the resolved scene blit. taps == 0 selects the title's clamped
    # 3x3 kernel. The viewport confines writes to the downed player's half.
    code = code.replace("    void Present(const Surface& front) override;", """
    void BlurScene(const State&, unsigned) override;
    void Present(const Surface& front) override;""")
    code = code.replace("float2 px = fwidth(i.uv);", """float2 px = fwidth(i.uv);
    if (opts.z == 0) {
        uint w,h; img.GetDimensions(w,h);
        float2 inset=0.5/float2(w,h);
        float2 lo=uvrect.xy+inset, hi=uvrect.xy+uvrect.zw-inset;
        [unroll] for(int row=-1;row<=1;++row) [unroll] for(int col=-1;col<=1;++col) {
            float weight=(col==0?2:1)*(row==0?2:1);
            c.rgb+=img.SampleLevel(ls,clamp(i.uv+float2(col,row)*opts.xy,lo,hi),0).rgb*weight;
        }
        return float4(c.rgb/16,img.SampleLevel(ls,clamp(i.uv,lo,hi),0).a);
    }""")
    code = code.replace("float(taps), mul};", """float(taps), mul};
    if (!taps) {cc[4]=uv[4];cc[5]=uv[5];}""")
    return '#include "xbe_coop_blur.h"\n' + code.replace("void VulkanBackend::BlitInto(", """
void VulkanBackend::BlurScene(const State& s, unsigned mask) {
    auto* t=FindTarget(s.rt,false);
    if(!t || !t->drawn || t->depth || !IsFrameTarget(*t))return;
    ImageRes src=Feedback(*t);
    if(!src.Valid())return;
    for(unsigned slot=0;slot<2;++slot)if(mask&(1u<<slot)){
        uc_coop_blur::Region r;
        if(!uc_coop_blur::Plan(t->w,t->h,t->gw,t->gh,slot,r))continue;
        PrepareBlitSource(src,false);
        VkFramebuffer fb;BeginTargetPass(t,nullptr,fb);
        std::array<float,4> vp{0,float(r.top),float(t->w),float(r.bottom-r.top)};
        BlitToImage(kBgra,t->w,t->h,src,r.constants,false,true,0,1,false,&vp);
    }
    boundRt_=boundDs_=nullptr;
}
void VulkanBackend::BlitInto(""")


emit("gpu/backend.h", (sdk / "gpu/backend.h").read_text().replace(
    "    virtual void Present(", """    virtual bool DeviceBusy(bool = false) { Flush(); return false; }
    virtual void BlurScene(const State&,unsigned) = 0;
    virtual void Present("""))
thread = (sdk / "gpu/render_thread.cpp").read_text().replace(
    "State, Draw, Clear, Copy", "State, Draw, Clear, Blur, Copy").replace(
    "    void Present(const Surface& front) override", """
    void BlurScene(const State& s, unsigned mask) override {
        SendState(s);
        Cmd c{Op::Blur}; c.a=mask;
        cur_->cmds.push_back(c);
        Use(s.rt.header);Written(s.rt);
    }
    void Present(const Surface& front) override""").replace(
    "            case Op::Copy:", "            case Op::Blur: inner_->BlurScene(state_,c.a); break;\n            case Op::Copy:")
thread = thread.replace("        Delta(&sent_.textures,", """
        // The prompt owner is scoped to this draw, independent of the GPU dirty bits.
        Delta(&sent_.uc_prompt_variant, &s.uc_prompt_variant, sizeof(s.uc_prompt_variant));
        Delta(&sent_.uc_prompt_player, &s.uc_prompt_player, sizeof(s.uc_prompt_player));
        Delta(&sent_.textures,""")
thread = thread.replace("    bool Busy(uint32_t resource) override", """
    uint64_t busy_probe_ = 0;
    bool DeviceBusy(bool after_clear) override {
        if (after_clear && !cur_->cmds.empty() && cur_->cmds.back().op == Op::Clear) {
            Submit();
            return true;
        }
        if (!cur_->cmds.empty() || cur_->id - 1 > busy_probe_) {
            cur_->cmds.push_back(Cmd{Op::Flush});
            busy_probe_ = Submit();
        }
        return done_.load(std::memory_order_acquire) < busy_probe_;
    }
    bool Busy(uint32_t resource) override""")
emit("render_thread.cpp", thread)
d3d = (sdk / "xdk/d3d8.cpp").read_text()
retail = (compat / "d3d8.cpp").read_text()


def section(start, end):
    a = retail.index(start)
    return retail[a:retail.index(end, a + len(start))]


# The common XDK scan misses these title-specific calls. Letting them fall
# through would poll console hardware or execute a recorded push buffer as code.
d3d = d3d.replace("#ifndef SYM_D3DDevice_BeginPush",
                    section("// 9A225 and", '#include "xdk/layout.h"') + "\n#ifndef SYM_D3DDevice_BeginPush")
# Borrow the title's public AddRef call, including the first parent retain.
# Incrementing Common alone frees the parent twice when changing targets.
d3d = change(d3d, "namespace {\n// the surface GetBackBuffer2", "namespace {\n// Diagnostic, with XBE_VK_TRACE_PACING",
             section("// A returned surface owns", "namespace {\nstd::atomic<uint32_t> g_presents"))
for binding in ("tex", "vb"):
    start = d3d.index(f"    AddRef(ctx, {binding});")
    end = d3d.index("    Release(ctx, old);", start) + len("    Release(ctx, old);")
    held = f"    const bool held = {binding} == old && old && (R32(old) & 0x780000u);\n"
    d3d = d3d[:start] + held + d3d[start:end].replace("    AddRef(", "    if (!held) AddRef(").replace(
        "    Release(", "    if (!held) Release(") + d3d[end:]
# The SDK's Walk decoder sees these for regular draws, but the game
# also sends visibility methods in its inline BeginPush/EndPush stream.
d3d = d3d.replace("            if (m == kInlineArray) {", """
            if (m==0x17C8 && g_backend) g_backend->VisibilityClear();
            if (m==0x17D0 && g_backend) {
                const uint32_t report=mem::VirtualFromPhysical(v & 0xFFFFFFu);
                if(report) g_backend->VisibilityReport(report,0);
            }
            if (m == kInlineArray) {""")
d3d += "\n" + section('#include "src/display_interval_policy.h"', '// configs written before')
d3d += section("#define SYM_UrbanChaos_VisibilityResult", "// synchronisation,")
d3d = d3d.replace("std::atomic<uint32_t> g_presents{0};",
                  "float g_present_x = 1, g_present_y = 1;\nstd::atomic<uint32_t> g_presents{0};")
d3d = d3d.replace("g_backend->Present(SurfaceOf(g_buffers[1]));", """{
        auto front = SurfaceOf(g_buffers[1]);
        front.present_x = g_present_x; front.present_y = g_present_y;
        g_backend->Present(front);
    }""")
d3d += "#define SYM_D3DDevice_SetBackBufferScale 003E5230\n" + section(
    "#define SYM_UrbanChaos_DeviceBusy", "// targets and presentation")
d3d += section("#define SYM_UrbanChaos_RunPushBuffer", "    static unsigned traces=0;") + "    return 0;\n}\n"
d3d = d3d.replace("HLE_STDCALL(D3DDevice_BlockUntilVerticalBlank, 0) {", """
static bool TrialCompletedDisplayInterval(const X86Context&);
HLE_STDCALL(D3DDevice_BlockUntilVerticalBlank, 0) {
    if (TrialCompletedDisplayInterval(ctx)) return 0;""")
emit("d3d8.cpp", d3d + """
namespace d3d {
void TrialDownedSceneBlur(unsigned mask) {
    if(!mask || (mask & ~3u))return;
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if(!g_backend || Dev(kDevRenderTarget)!=(kDevBackBuffer!=xdk::kUnknown?Dev(kDevBackBuffer):g_buffers[1]))return;
    Walk(Dev(kDevPush));
    g_backend->BlurScene(g_state,mask);
}
}
""")


main = (sdk / "app/main_sdl.cpp").read_text()
main = change(main, "std::filesystem::path ExeDir() {", "\n}", '''std::filesystem::path ExeDir() {
    // AppImage and RecompLauncher may put the executable on a read-only filesystem.
    const auto* dir = std::getenv("UCRR_RUNTIME_ROOT");
    return dir && *dir ? std::filesystem::path(dir) : std::filesystem::current_path();''')
main = '#include "xbe_trial_graphics_ui.h"\n' + main
# Resolve the desktop mode only after SDL has enumerated the displays.
video = main[main.index("    if (!SDL_Init(SDL_INIT_VIDEO)) {"):main.index("    app::InstallStopWatchdog();")]
main = main.replace(video, "").replace("    app::Load();", video + "    app::Load();")
# The launcher already captures stderr to a bounded file on opt-in.
main = main.replace('    logx::Init(app::ExeDir() / "logs", log, relaunched);', '')
main = main.replace("    io.IniFilename = nullptr;", """    io.IniFilename = nullptr;
    TrialGraphicsFonts(game.dir);""")
emit("main_sdl.cpp", main)
settings = (sdk / "app/settings.cpp").read_text()
# Burner stores aspect_ratio as a menu index. Let kGame.options own this key.
settings = settings.replace('                  {"aspect_ratio", s.aspect_ratio},\n', '')
emit("settings.cpp", settings)
files = (sdk / "app/game_files.cpp").read_text().replace(
    "bool match = sha == kImageSha1;",
    'bool match = sha == kImageSha1 || sha == "63805aa38ca20ac1db0712cba47dbcf38406ac58";')
emit("game_files.cpp", files)
# Share the title's read-only overrides, disc read-ahead and raw account
# partition protections. Session progress markers use the Windows watchdog.
filesystem = (compat / "files.cpp").read_text().replace('../common/', '')
filesystem = filesystem[filesystem.index('#include "xbe_language.h"'):]
while '    if (logx::SessionEnabled() && uc_progress::MapFile(name))' in filesystem:
    filesystem = change(filesystem, '#ifdef UC_BURNER_RELEASE\n    if (logx::SessionEnabled()',
                        '    LOG_FIRST(400, "open %s"', '')
emit("files.cpp", filesystem)
emit("gpu/state.h", (sdk / "gpu/state.h").read_text().replace(
    "uint32_t data = 0, format = 0, size = 0;\n};\n\nstruct State {",
    "uint32_t data = 0, format = 0, size = 0;\n    float present_x = 1, present_y = 1;\n};\n\nstruct State {").replace(
    "struct State {", "struct State {\n    mutable unsigned uc_prompt_variant=0, uc_prompt_player=0;"))
info = (common / "game_info.cpp").read_text()
info = '''#include "input/input.h"
#include <cstdlib>
extern const char kImageSha1[] = "fb9bbe0028b52f60a1b57b35b873093f334c2ce0";
extern const unsigned kImageTitleId = 0x534300F7u;
''' + info
info = info.replace('"UrbanChaosXbeTrial"', '"urbanchaos"').replace(
    ".message = TrialInputMessage,", ".message = nullptr,").replace(
    "    .rumble = nullptr,", "    .rumble = nullptr, .mouse = TrialInputMouse,").replace(
    ".init = []{", '''.init = []{
        if (const char* root = std::getenv("UCRR_GAME_ROOT")) app::Get().game = root;
        ''')
emit("game_info.cpp", info)

language = (common / "xbe_custom_language.h").read_text().replace("#include <windows.h>", "")
language = change(language, "    const auto flags=GetFileAttributesW", "    return directory||", '''
    std::error_code ec;
    const auto status = fs::symlink_status(path,ec);
    if (ec || fs::is_symlink(status) || fs::is_directory(status)!=directory) return false;
''')
emit("xbe_custom_language.h", language)
emit("xbe_language.cpp", (common / "xbe_language.cpp").read_text())
for name in ("xbe_spanish_ui.h", "xbe_weapon_wheel_ui.cpp"):
    emit(name, (common / name).read_text())
emit("xbe_arm_mesh.h", (compat / "xbe_arm_mesh.h").read_text())

art.adapt(common, compat, sdk, emit)
graphics = (compat / "xbe_graphics_settings.cpp").read_text().replace("#include <windows.h>", "")
graphics = change(graphics, "    const auto window=static_cast<HWND>", "    if(width<=0", '''
    auto [width,height] = app::OutputPixels();
''')
graphics = change(graphics, "    HMONITOR monitor=", "        message=\"This monitor", '''
    const auto desktop=app::Desktop();
    if(s.width>desktop.width || s.height>desktop.height) {
''')
emit("xbe_graphics_settings.cpp", graphics)
from input.stage import adapt as adapt_input, adapt_sdl
emit("native_controls.inc", adapt_input(common))
emit("sdl_input.cpp", adapt_sdl(sdk))
emit("xbe_controls_ui.inc", (common / "xbe_controls_ui.inc").read_text())
prompts = (compat / "xbe_pc_prompt_art.cpp").read_text().replace('#include <windows.h>', '#include <cairo.h>')
prompts = change(prompts, "static void pc_hud_line", "    auto key=[&](unsigned row", '#include "prompts.inc"\n')
prompts = prompts.replace("    SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);", "")
emit("prompts.cpp", prompts[:prompts.index("int native_hud_keycap(")])
fonts = (compat / "xbe_frontend_fonts.cpp").read_text().replace('../common/', '')
emit("xbe_frontend_fonts.cpp", fonts)
ui = (common / "xbe_trial_graphics_ui.cpp").read_text().replace(
    "#include <windows.h>", '#include "input/keys.h"\n#include <SDL3/SDL.h>\n#include <imgui.h>')
rc.stage(common,sdk,emit)
ui = guide.adapt(rc_ui.adapt(ui, common, emit, guide=True), common, emit)
ui = change(ui, "    MONITORINFOEXW monitor", "    add(app::Output());", "    add(app::Desktop());\n")
ui = ui.replace("if(PostMessageW(static_cast<HWND>(app::Window()),WM_CLOSE,0,0))",
                "SDL_Event quit{};quit.type=SDL_EVENT_QUIT;if(SDL_PushEvent(&quit))")
ui = change(ui, "bool TrialGraphicsMessage(", "void TrialGraphicsFonts(", "")
ui = ui.replace("void TrialGraphicsUi() {", """void TrialGraphicsUi() {
    if (!TrialOnlineGuideOpen() && TrialGraphicsOpen() && (ImGui::IsKeyPressed(ImGuiKey_Enter,false) ||
        (ImGui::IsKeyPressed(ImGuiKey_Space,false) && !frontend_text_entry)) &&
        !frontend_transition && !trial_controls::CaptureWaiting(controls_player))
        native_confirm_generation=navigation_generation.load();
""")
emit("xbe_trial_graphics_ui.cpp", ui)
