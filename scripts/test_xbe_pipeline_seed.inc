// Included by the standalone shader-cache test. No title data or game window.
#include <chrono>
#include <cstddef>
#include "xbe_pipeline_warm.h"
#define UC_BURNER_RELEASE
namespace pipeline_test {
static uint64_t hash_calls=0;
/* KEY */
constexpr uint32_t kBlendDestColor=0x306, kFillWireframe=0x1b01, kCullCw=0x900;
enum class Topology { Points };
struct D3D12Backend {
    ComPtr<ID3D12Device> dev_;
    ComPtr<ID3D12RootSignature> root_;
    std::unordered_map<uint64_t,ComPtr<ID3DBlob>> blobs_;
    std::unordered_map<uint64_t,ComPtr<ID3D12PipelineState>> psos_;
/* HASH_FIELDS */
    bool CreateRootSignature();
    void ExpandPoints(D3D12_GRAPHICS_PIPELINE_STATE_DESC&) { CHECK(false); }
    void FillPipelineDesc(const PsoKey&,ID3DBlob*,ID3DBlob*,D3D12_GRAPHICS_PIPELINE_STATE_DESC&) const;
    ID3D12PipelineState* EnsurePipeline(const PsoKey&,ID3DBlob*,ID3DBlob*,uc_xbe_shader_cache::PipelineWarmBatch* = nullptr);
    void WarmPipelines(uint32_t,uc_xbe_shader_cache::PipelineWarmBatch&);
};
/* FUNCTIONS */
/* DEPTH_CHECK */

static int Run(const char* directory) {
    namespace cache=uc_xbe_shader_cache;
    D3D12Backend backend;
    CheckPixelHashes(backend);
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> adapter;
    CHECK(SUCCEEDED(CreateDXGIFactory2(0,IID_PPV_ARGS(&factory))));
    if (!GetEnvironmentVariableW(L"UC_TEST_PIPELINES_HARDWARE",nullptr,0))
        CHECK(SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))));
    CHECK(SUCCEEDED(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&backend.dev_))));
    CHECK(backend.CreateRootSignature() && backend.root_);
    cache::PipelineWarmBatch empty;
    backend.WarmPipelines(4,empty);
    empty.Finish(backend.psos_);
    CHECK(backend.psos_.empty());
    cache::Seed()=cache::Store(std::filesystem::path(directory),cache::CompilerIdentity(),false);
    cache::Warm([&](const std::string& src,const std::string& entry,const std::string& profile,ID3DBlob* code){
        auto seed=Hash(profile.data(),profile.size());
        seed=Hash(entry.data(),entry.size(),seed);
        backend.blobs_[Hash(src.data(),src.size(),seed)]=code;
    });
    static constexpr PsoKey states[]={
#include "xbe_pipeline_seed.inc"
    };
    using Clock=std::chrono::steady_clock;
    for (uint32_t n : {4u,1u,2u}) {
        backend.psos_.clear();
        const auto start=Clock::now();
        cache::PipelineWarmBatch batch;
        backend.WarmPipelines(n,batch);
        CHECK(backend.psos_.empty());
        batch.Finish(backend.psos_);
        const auto ready=Clock::now();
        const auto count=backend.psos_.size();
        size_t depthKeys=0;
        // Use independently zeroed keys as the game does on a draw.
        for (const auto& state : states) {
            PsoKey k;
            std::memset(&k,0,sizeof(k));
            k=state;
            if (k.samples>1) k.samples=n;
            auto it=backend.psos_.find(Hash(&k,sizeof(k)));
            CHECK(it!=backend.psos_.end() && it->second);
            CHECK(backend.EnsurePipeline(k,backend.blobs_.at(k.vs).Get(),backend.blobs_.at(k.ps).Get())==it->second.Get());
            const auto before=hash_calls;
            CHECK(backend.EnsurePipeline(k,backend.blobs_.at(k.vs).Get(),backend.blobs_.at(k.ps).Get())==it->second.Get());
            CHECK(hash_calls==before);
            auto& depthHash=backend.shadow_depth_hash_;
            auto* fast=FindShadowDepth(backend.psos_,k,depthHash,true,false,false);
            if (state.samples==1 && ShadowDepthKey(k)) {
                ++depthKeys;
                CHECK(fast && fast!=it->second.Get());
                CHECK(!FindShadowDepth(backend.psos_,k,depthHash,false,false,false));
                CHECK(!FindShadowDepth(backend.psos_,k,depthHash,true,true,false));
                CHECK(!FindShadowDepth(backend.psos_,k,depthHash,true,false,true));
                k.ps=0xf411cc2628d74415ULL; // transparent cutouts
                CHECK(!FindShadowDepth(backend.psos_,k,depthHash,true,false,false));
            } else CHECK(!fast);
        }
        const auto done=Clock::now();
        CHECK(count==backend.psos_.size());
        CHECK(batch.Size() && batch.Size()<=count);
        // Each shared object must agree with every independently rebuilt
        // descriptor, including its input layout and complete shader bytecode.
        std::unordered_map<ID3D12PipelineState*,std::string> identities;
        for (const auto& original : states) {
            PsoKey state;
            std::memset(&state,0,sizeof(state));
            state=original;
            if (state.samples>1) state.samples=n;
            auto check=[&](const PsoKey& k) {
                D3D12_INPUT_ELEMENT_DESC el[16]{};
                D3D12_GRAPHICS_PIPELINE_STATE_DESC d{};
                d.InputLayout={el,FillInputLayout(k,el)};
                auto* vs=backend.blobs_.at(k.vs).Get();
                auto* ps=k.ps?backend.blobs_.at(k.ps).Get():nullptr;
                backend.FillPipelineDesc(k,vs,ps,d);
                const auto id=cache::PipelineKey(d);
                auto* actual=backend.EnsurePipeline(k,vs,ps);
                CHECK(!id.empty() && actual && identities.try_emplace(actual,id).first->second==id);
            };
            check(state);
            if (ShadowDepthKey(state)) { state.ps=0; check(state); }
        }
        CHECK(count==backend.psos_.size());
        CHECK(depthKeys==4 && (n!=4 || count==std::size(states)+depthKeys));
        std::printf("PASS %ux MSAA, %zu pipelines, %zu hits, %.3f ms warm, %.3f ms replay\n",
            n,count,std::size(states)+depthKeys,std::chrono::duration<double,std::milli>(ready-start).count(),
            std::chrono::duration<double,std::milli>(done-ready).count());
        if (n==1) for (const auto& state : states)
            if (ShadowDepthKey(state)) CheckShadowDepth(backend,state);
    }
    // Duplicate descriptors share work. Failed optional work must leave the
    // ordinary path free to build the exact pipeline at first use.
    backend.psos_.clear();
    const auto& key=states[0];
    auto* vs=backend.blobs_.at(key.vs).Get();
    auto* ps=backend.blobs_.at(key.ps).Get();
    cache::PipelineWarmBatch failed;
    for(int i=0;i<2;++i) CHECK(!backend.EnsurePipeline(key,vs,ps,&failed));
    CHECK(failed.Size()==1);
    cache::PipelineWarmBatch aliases;
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    uint32_t words[]={1,1,2};
    for (size_t i=0;i<3;++i) {
        desc.VS={words+i,sizeof(words[i])};
        aliases.Add(i,desc);
    }
    CHECK(aliases.Size()==2);
    failed.Start(nullptr);
    failed.Finish(backend.psos_);
    CHECK(backend.psos_.empty() && backend.EnsurePipeline(key,vs,ps));
    cache::FlushWrites();
    std::error_code error;
    std::filesystem::remove_all(app::fixture_directory,error);
    CHECK(!error);
    return 0;
}
}
#undef UC_BURNER_RELEASE
