"""Keep the title's HD art manifest, file integrity checks and fallback logic."""


def replace_block(text, start, end, replacement):
    begin = text.index(start)
    return text[:begin] + replacement + text[text.index(end, begin + len(start)):]


def once(text, original, replacement):
    if text.count(original) != 1:
        raise ValueError(f"Expected exactly one Linux HD UI anchor: {original}")
    return text.replace(original, replacement)


def host(name, text, compat):
    if name == "gpu/state.h":
        text = once(text, "struct State {", """struct State {
    uint32_t uc_fog_pass=0, uc_fog_params_valid=0, uc_coop_blur_view=0;
    float uc_fog_params[5]{};""")
        return once(text, "    void CopyFrom(const State& o) {", """    void CopyFrom(const State& o) {
        uc_fog_pass=o.uc_fog_pass; uc_fog_params_valid=o.uc_fog_params_valid;
        uc_coop_blur_view=o.uc_coop_blur_view;
        for(unsigned i=0;i<5;++i)uc_fog_params[i]=o.uc_fog_params[i];
        uc_prompt_variant=o.uc_prompt_variant; uc_prompt_player=o.uc_prompt_player;""")
    if name == "render_thread.cpp":
        # StatePieces starts at s.simple. These draw-local fields precede it.
        return once(text, "        Delta(&sent_.textures,", """        Delta(&sent_.uc_fog_pass, &s.uc_fog_pass, sizeof(s.uc_fog_pass));
        Delta(&sent_.uc_fog_params_valid, &s.uc_fog_params_valid, sizeof(s.uc_fog_params_valid));
        Delta(&sent_.uc_coop_blur_view, &s.uc_coop_blur_view, sizeof(s.uc_coop_blur_view));
        if(s.uc_fog_params_valid)
            Delta(sent_.uc_fog_params, s.uc_fog_params, sizeof(s.uc_fog_params));
        Delta(&sent_.textures,""")
    if name == "d3d8.cpp":
        text = once(text,"HLE_STDCALL(D3DDevice_DrawVerticesUP, 4) {", """#include "xbe_smooth_fog_state.h"
#include "xbe_coop_aim_blur_render.h"
HLE_STDCALL(D3DDevice_DrawVerticesUP, 4) {""")
        retail=(compat/"d3d8.cpp").read_text()
        capture=retail[retail.index("    gpu::CaptureSmoothFogPass("):retail.index("    struct ResetCoopAimBlurView")]
        draw="    DrawUp(a[0], a[1], HostPtr(a[2]), a[3]);"
        blur=retail[retail.index("    g_state.uc_coop_blur_view=a[0]"):retail.index(draw)]
        return once(text,draw,"    if(a[0]==8&&a[1]==4){\n    Walk(Dev(kDevPush));\n"+
                    capture.replace("(g_state,", "(g_state_data,")+"    }\n"+
                    blur.replace("g_state.", "g_state_data.")+draw+"""
    g_state_data.uc_coop_blur_view=0;
    g_state_data.uc_fog_pass=0;
    g_state_data.uc_fog_params_valid=0;""")
    return text


def signed_lighting(text):
    # The same Xbox normalization cube is also bound as ordinary unsigned
    # colour. Its sign mask selects a different GPU image before filtering.
    text = once(text,'#include "gpu/texture_pack.h"', '''#include "xbe_signed_lighting.h"
#include "gpu/texture_pack.h"''')
    text = once(text, 'struct Tex {', 'struct Tex {\n    uint32_t signs=0;')
    text = once(text, 'std::unordered_map<uint64_t, Tex> textures_;',
                'std::unordered_map<uc_xbe_signed::TextureKey, Tex, uc_xbe_signed::TextureKeyHash> textures_;')
    text = once(text, '    const uint64_t key = uint64_t(palette.va) << 32 | d.data;', '''
    const uc_xbe_signed::TextureKey key{d.data,palette.va,
        uc_xbe_signed::CubeSigns(d,s.tss[stage][kTssColorSign])};''')
    text = text.replace('CreateTexImage(Tex& tx, const TextureDesc& d, const FormatInfo& fi)',
                        'CreateTexImage(Tex& tx, const TextureDesc& d, const FormatInfo& fi, uint32_t signs)')
    text = text.replace('CreateTexImage(tx, d, fi)', 'CreateTexImage(tx, d, fi, key.signs)')
    text = once(text, 'tx.fmt = HostFormatVk(fi.host);',
                'tx.signs=signs; tx.fmt = signs ? VK_FORMAT_R32G32B32A32_SFLOAT : HostFormatVk(fi.host);')
    return once(text, 'DecodeLevel(d, l, f, p, colours, px, pitch); }', '''DecodeLevel(d, l, f, p, colours, px, pitch); }
        if(tx.signs)uc_xbe_signed::Expand(px,pitch,tx.signs);''')


def fog(text):
    text = once(text, '#include "gpu/texture_pack.h"', '''#include "gpu/texture_pack.h"
#include "uc_fog.h"
extern bool TrialDistanceFog, TrialSmoothFog;
extern uint32_t TrialFogDistanceMode;''')
    text = once(text, '    VkImageView BindTexture(', '''    Tex fog_table_;
    float fog_params_[5]{};
    VkImageView FogSource(const State&,const TextureDesc&,DrawTextures&);
    void FogMode(const State&,DrawTextures&);
    VkImageView BindTexture(''')
    text = once(text,'bool VulkanBackend::Init(uint32_t width, uint32_t height) {','''#include "art/fog.inc"
bool VulkanBackend::Init(uint32_t width, uint32_t height) {
    if (!g_shader_hooks) g_shader_hooks=&fog_shaders;''')
    text = once(text, '    if (DepthCopyDraw(s)) return;', '''    if (s.uc_fog_pass==1 && !TrialDistanceFog) return;
    if (DepthCopyDraw(s)) return;''')
    text = once(text, '    auto tit = targets_.find(SizedTargetKey(d.data, fi.depth, d.width, d.height));',
                '''    if (stage==0 && s.uc_fog_pass==1)
        if (auto view=FogSource(s,d,stages)) return view;
    auto tit = targets_.find(SizedTargetKey(d.data, fi.depth, d.width, d.height));''')
    text = once(text, '    PixelKey pk = MakePixelKey(s, stages.info);', '''    if (s.uc_fog_pass==1) FogMode(s,stages);
    PixelKey pk = MakePixelKey(s, stages.info);''')
    text = once(text, '    FillFog(s, sh.prog, c);', '''    FillFog(s, sh.prog, c);
    if(stages.info[1].flags&kDistantFog) {
        float p[5];
        if(FogDistanceParams(s.uc_fog_params,1,p)){
            std::memcpy(c.ext,p,sizeof c.ext); c.fog_color[0]=p[4];
        }
    }''')
    return once(text, '    textures_.clear();', '    textures_.clear();\n    DestroyImage(fog_table_.res);')


def curves(compat):
    source=(compat/"xbe_smooth_fog.h").read_text()
    source=source.replace('#include "gpu/ext.h"', '#include "gpu/texture.h"')
    source=replace_block(source,'constexpr DXGI_FORMAT','inline bool SmoothFogTextures(',
                         'template<class Target>\n')
    source=replace_block(source,'inline bool AnalyticFogPixels(', 'inline bool FogDistanceParams(', '')
    return replace_block(source,'template<class Constants>', '// Pre-truncation', '')


def aim_sample(compat):
    # The SDK already has a per-stage UV clamp. Reuse it and the original
    # per-tap clamp helper for the wide downsampler without growing constants.
    source=(compat/"xbe_coop_aim_blur_sample.h").read_text()
    source=replace_block(source, "    // Existing shaders keep", "    return true;", "")
    source=source.replace("float4 lt[56];", "float4 jitter;")
    return source.replace("coop_blur_crop", "uvrect[0]").replace(
        ' || source.find("uvrect[0]")!=std::string::npos', '')


def artwork_tests(compat,emit):
    # Share the Windows CPU fixtures without compiling their D3D12 backends.
    lighting=(compat/"test_signed_lighting.cpp").read_text()
    lighting=replace_block(lighting,"#include <windows.h>",'#include "cpu/x86_ops.h"', "")
    lighting=lighting.replace("using Microsoft::WRL::ComPtr;","")
    lighting=lighting[:lighting.index("static void Ok(HRESULT")]
    checks=(compat/"test_smooth_fog.cpp").read_text()
    capture=checks[checks.index("static void Contracts()"):checks.index("    ownership::D3D12Backend route;")]
    curve=checks[checks.index("    std::vector<uint16_t> rgba(65536*4),unchanged"):checks.index("    assert(!gpu::FogPrecisionRequired(false,0));")]
    emit("test_art.cpp", lighting + '''
#include "uc_fog.h"
#include "native/environment_fog.h"
''' + capture + curve + '''
}
int main(){Retail();Contracts();std::puts("PASS signed cube masks, fog capture and 65,536 lookup entries");}
''')
    world=(compat/"test_xbe_world_textures.cpp").read_text()
    world=replace_block(world," auto directory=std::filesystem::temp_directory_path()", "assert(ReadEntries(directory).empty());", """
 char folder[]="/tmp/uc-world-XXXXXX";
 assert(mkdtemp(folder));
 const std::filesystem::path directory(folder);
 """)
    emit("test_world.cpp",world)


def restored(text):
    text = replace_block(text, "#include <windows.h>", "#include <algorithm>", """#include <openssl/sha.h>
#include <png.h>
#include <cstdlib>
""")
    text = replace_block(text, "using Microsoft::WRL::ComPtr;", "inline bool MatchesDigest", """
inline bool Digest(std::span<const uint8_t> bytes,std::array<uint8_t,32>& result) {
    return SHA256(bytes.data(),bytes.size(),result.data())!=nullptr;
}
""")
    text = replace_block(text, "    std::array<wchar_t,32768>", "inline bool Bounds", """
    if(const auto* root=std::getenv("UCRR_PACKAGE_ROOT");root&&*root)
        return std::filesystem::path(root)/"hd-ui";
    return std::filesystem::current_path()/"hd-ui";
}
""")
    text = replace_block(text, "inline bool Pixels(", "inline bool BoundSprite",
                         '#include "art/png_loader.inc"\n')
    text = replace_block(text, "    struct Apartment {", "    for(size_t i=0;i<pixels;i+=4)", """
    Image image;
    if(!DecodeApproved(row, bytes, original, source_alpha, image))return false;
    const size_t pixels=image.bgra.size();
""")
    return text.replace("before WIC sees it", "before libpng sees it")


def fixture(text):
    text = replace_block(text, "    ComPtr<IWICImagingFactory>", "static bool Same", """
    png_image image{};
    image.version=PNG_IMAGE_VERSION;image.format=PNG_FORMAT_BGRA;
    image.width=width;image.height=height;
    CHECK(png_image_write_to_file(&image,path.c_str(),0,pixels.data(),0,nullptr));
    png_image_free(&image);
}
""")
    text = replace_block(text, "    // The loader must also work", "    PlacementChecks", """
    std::string pattern=(std::filesystem::temp_directory_path()/"uc-hd-restored-XXXXXX").string();
    CHECK(mkdtemp(pattern.data()));
    const std::filesystem::path directory(pattern);
""")
    return text.replace("    CoUninitialize();", "").replace("WIC alpha", "libpng alpha")


def vulkan(text):
    text = signed_lighting(text)
    text = fog(text)
    text = once(text, '#include "gpu/texture_pack.h"', '''#include "gpu/texture_pack.h"
#include "xbe_hd_ui.h"
#include "xbe_graphics_settings.h"
#include "xbe_pc_prompts.h"
#include "xbe_world_textures.h"
#include "uc_coop_sample.h"
#include "xbe_graffiti_alpha.h"''')
    text = once(text, 'struct Tex {', '''struct Replacement {
    uint32_t width, height;
    std::span<const std::vector<uint8_t>> levels;
    VkFormat format = VK_FORMAT_B8G8R8A8_UNORM;
};
struct Tex {
    bool graffiti = false;
    unsigned prompt = 0;''')
    text = once(text, 'struct DrawTextures {', '''constexpr uint8_t kTexGraffiti=8, kTexCoopAim=16;
struct DrawTextures {
    float coop_crop[4]{};''')
    text = once(text, '    bool feedback = &t == drawRt_; stages.rt[stage] = true;', '''
    if(stage==0 && !t.depth && d.linear && s.uc_coop_blur_view &&
       CoopAimBlurBounds(s.uc_coop_blur_view-1,t.w,t.h,stages.coop_crop))
        info.flags|=kTexCoopAim;
    bool feedback = &t == drawRt_; stages.rt[stage] = true;''')
    text = once(text, '    FillFog(s, sh.prog, c);', '''    FillFog(s, sh.prog, c);
    if (stages.info[0].flags & kTexCoopAim)
        std::memcpy(c.uvrect[0],stages.coop_crop,sizeof stages.coop_crop);''')
    text = once(text, '    sh.ps = CompileModule(PixelHlsl(pk), "main", true, sh.ph);', '''
    auto pixel=PixelHlsl(pk);
    if ((pk.tex[0].flags & (kTexCoopAim|kTexWide))==(kTexCoopAim|kTexWide))
        CoopAimBlurShader(pixel);
    if(pk.tex[0].flags & kTexGraffiti) {
        constexpr std::string_view test="alphatest(outc.a);";
        auto at=pixel.find(test);
        if (at!=std::string::npos) pixel.insert(at+test.size(),"outc.a = saturate(outc.a) * 0.5;");
    }
    sh.ps = CompileModule(pixel, "main", true, sh.ph);''')
    text = once(text, "uint32_t gen = 0;   // texture_pack", "uint64_t gen = 0;   // texture_pack")
    text = once(text, "const uint32_t gen = tx.gen;", "const uint64_t gen = tx.gen;")
    text = once(text, "    bool UploadReplacement(", """    struct PromptSlot {
        Tex texture;
        TrialPromptInput input;
        std::chrono::steady_clock::time_point updated;
        bool hd = false;
    } prompts_[6];
    VkImageView BindPrompt(unsigned, unsigned, unsigned, const TextureDesc&, bool);
    bool UploadReplacement(""")
    text = text.replace("const texture_pack::Image& img, uint64_t hash",
                        "const Replacement& img, uint64_t hash")
    text = once(text, "tx.fmt = VK_FORMAT_B8G8R8A8_UNORM; tx.levels = uint32_t(img.levels.size());",
                "tx.fmt = img.format; tx.levels = uint32_t(img.levels.size());")
    text = once(text, 'struct StagePalette {', '#include "art/prompt.inc"\nstruct StagePalette {')
    text = once(text, '    const uint32_t packGen = texture_pack::Generation();', '''
    const bool hd = trial_graphics::HdUi();
    const bool world = trial_graphics::WorldTextures();
    const uint64_t packGen = (uint64_t(texture_pack::Generation()) << 2) | (unsigned(world) << 1) | hd;''')
    text = once(text, '            bool replaced = false;', '''            bool replaced = false;
            const auto prompt = uc_pc_prompts::Match(d, p, total);
            const bool graffiti = !d.cube && d.depth==1 && !d.linear && !fi.depth &&
                uc_graffiti_alpha::Match(d.width,d.height,d.format,p,total);
            if (!d.cube && d.depth == 1 && !d.linear && !fi.depth && d.format != 0x0B) {
                if (world) {
                    if (auto* entry = uc_world_textures::Match(d.width, d.height, d.format, p, total)) {
                        uc_world_textures::Image image;
                        if (uc_world_textures::Load(*entry, image))
                            replaced = UploadReplacement(tx, d, {image.width, image.height, image.mips,
                                VK_FORMAT_BC3_UNORM_BLOCK}, reinterpret_cast<uintptr_t>(entry));
                    }
                }
                if (!replaced && hd) {
                    if (auto* image = uc_hd_ui::Match(d.width, d.height, d.format, p, total))
                        replaced = UploadReplacement(tx, d, {image->width, image->height, {&image->bgra, 1}},
                            reinterpret_cast<uintptr_t>(image));
                }
            }''')
    text = once(text, 'if ((app::Get().texture_pack || app::Get().texture_dump)',
                'if (!replaced && (app::Get().texture_pack || app::Get().texture_dump)')
    text = once(text, 'UploadReplacement(tx, d, *img, h);',
                'UploadReplacement(tx, d, {img->width, img->height, img->levels}, h);')
    text = once(text, '                UploadTexImage(tx, d, fi, p, colours);\n            }', '''                UploadTexImage(tx, d, fi, p, colours);
            }
            tx.prompt = prompt;
            tx.graffiti = graffiti;''')
    text = once(text, 'skip_dump:;\n    }', '''skip_dump:;
    }
    if (tx.prompt)
        if (auto view = BindPrompt(tx.prompt, s.uc_prompt_variant, s.uc_prompt_player, d, hd)) return view;
    if (tx.graffiti && uc_graffiti_alpha::Eligible(true,stage,s.simple[kMBlendEnable>>2],
          s.simple[kMSrcBlend>>2],s.simple[kMDestBlend>>2],s.simple[kMBlendOp>>2],
          s.simple[kMColorWriteEnable>>2])) info.flags|=kTexGraffiti;''')
    return once(text, '    textures_.clear();',
                '    textures_.clear();\n    for (auto& slot : prompts_) DestroyImage(slot.texture.res);')


def adapt(common, compat, sdk, emit):
    emit("uc_fog.h",curves(compat))
    emit("uc_coop_sample.h",aim_sample(compat))
    artwork_tests(compat,emit)
    emit("xbe_hd_ui_restored.h", restored((compat / "xbe_hd_ui_restored.h").read_text()))
    world = (compat / "xbe_world_textures.h").read_text()
    emit("xbe_world_textures.h", once(world, 'uc_hd_ui::restored::Directory().parent_path()',
                                      'std::filesystem::current_path()'))
    for name in ("xbe_ledge_uv.h", "xbe_graffiti_alpha.h", "xbe_hd_ui_artwork.h", "xbe_hd_ui.cpp"):
        emit(name, (compat / name).read_text())
    emit("test_hd_ui_restored.cpp", fixture((compat / "test_hd_ui_restored.cpp").read_text()))
    emit("test_hd_ui.cpp", (compat / "test_hd_ui.cpp").read_text())
    emit("vulkan.cpp", vulkan((sdk / "gpu/vulkan.cpp").read_text()))
