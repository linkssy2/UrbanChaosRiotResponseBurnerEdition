// The title samples Z24S8 as colour in the distance-fog quad. The Vulkan
// depth attachment never passes through guest RAM. Load the matching pixel
// and reconstruct the two bytes used by the authored dependent GB fetch.
enum : uint8_t { kPackedFog = 1, kDistantFog = 2 };
struct FogShaders final : ShaderHooks {
    std::string Fetched(const TexInfo& info, int stage) const override {
        if (stage==0 && (info.flags & kPackedFog)) return R"(
    float ucDepth = tex0.Load(int3(int2(i.pos.xy),0)).r;
#ifdef XBE_PS_REVERSED_DEPTH
    ucDepth = 1.0 - ucDepth;
#endif
    uint ucZ24 = (uint)round(saturate(ucDepth)*16777215.0);
    t0 = float4(ucZ24 & 255, (ucZ24 >> 8) & 255, ucZ24 >> 16, 0) / 255.0;
)";
        if (stage==1 && (info.flags & kDistantFog)) return R"(
    float ucDistance = ext.y / (ucDepth - ext.x);
    float ucWeight = ucZ24==16777215 ? 1.0 : saturate((ucDistance-ext.z)/(ext.w-ext.z));
    t1 = float4(1,1,1,ucWeight*fogcolor.x);
)";
        return {};
    }
};
const FogShaders fog_shaders;

VkImageView VulkanBackend::FogSource(const State& s, const TextureDesc& d, DrawTextures& stages) {
    if (g_shader_hooks!=&fog_shaders || !s.ps || (s.rs[kRsPsTextureModes]&1023u)!=0x201 ||
        !drawRt_ || drawDs_ || s.scissor_count || s.viewport.x || s.viewport.y ||
        s.viewport.w!=drawRt_->gw || s.viewport.h!=drawRt_->gh ||
        !s.textures[1] || !Describe(s.textures[1],stages.desc[1]) ||
        !SmoothFogTextures(d,stages.desc[1],*drawRt_)) return VK_NULL_HANDLE;
    auto it=targets_.find(SizedTargetKey(d.data,true,d.width,d.height));
    if (it==targets_.end()) return VK_NULL_HANDLE;
    auto& depth=it->second;
    if (!depth.depth || depth.data!=d.data || depth.w!=drawRt_->w || depth.h!=drawRt_->h ||
        !depth.drawn || !HasStencil(depth.res.format)) return VK_NULL_HANDLE;
    auto& image=Resolved(depth);
    if (!image.SampleView()) return VK_NULL_HANDLE;
    Transition(image,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    stages.rt[0]=true;
    stages.info[0].flags|=kPackedFog;
    return image.SampleView();
}

void VulkanBackend::FogMode(const State& s, DrawTextures& stages) {
    if (!s.uc_fog_params_valid || !(stages.info[0].flags&kPackedFog) || !stages.view[1]) return;
    float p[5];
    if (TrialFogDistanceMode==1) {
        if (FogDistanceParams(s.uc_fog_params,1,p)) stages.info[1].flags|=kDistantFog;
        return;
    }
    if (!TrialSmoothFog) return;
    // Use the exact pre-truncation curve from the title's Windows port.
    // Keep a single immutable image until the source parameters change.
    if (!fog_table_.res.Valid() || std::memcmp(fog_params_,s.uc_fog_params,sizeof fog_params_)) {
        std::vector<uint16_t> rgba(256*256*4);
        if (!SmoothFogTable(s.uc_fog_params,rgba.data(),true)) return;
        std::vector<uint8_t> bytes(rgba.size()*2);
        std::memcpy(bytes.data(),rgba.data(),bytes.size());
        if (!UploadReplacement(fog_table_,stages.desc[1],
              {256,256,{&bytes,1},VK_FORMAT_R16G16B16A16_UNORM},fog_table_.repl+1)) {
            DeferDestroyImage(fog_table_.res); fog_table_={}; return;
        }
        std::memcpy(fog_params_,s.uc_fog_params,sizeof fog_params_);
    }
    stages.view[1]=fog_table_.res.SampleView();
}
