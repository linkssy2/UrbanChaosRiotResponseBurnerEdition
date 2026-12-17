#define NOMINMAX
#include <windows.h>
#include <dxgi1_4.h>
#include "xbe_texture_pages.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using Microsoft::WRL::ComPtr;
using uc_texture_pages::Pool;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x); std::exit(1); } } while(0)
#define OK(x) CHECK(SUCCEEDED(x))

static D3D12_RESOURCE_DESC Texture(UINT w, UINT h, UINT16 levels, DXGI_FORMAT format) {
    D3D12_RESOURCE_DESC d{};
    d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width=w; d.Height=h; d.DepthOrArraySize=1; d.MipLevels=levels;
    d.Format=format; d.SampleDesc.Count=1;
    return d;
}

struct Gpu {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    uint64_t serial=0;
    Gpu(bool warp) {
        ComPtr<IDXGIFactory4> factory; OK(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
        ComPtr<IDXGIAdapter1> adapter;
        if (warp) { OK(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))); }
        else { OK(factory->EnumAdapters1(0,&adapter)); }
        DXGI_ADAPTER_DESC1 a{}; OK(adapter->GetDesc1(&a));
        CHECK(warp || !(a.Flags&DXGI_ADAPTER_FLAG_SOFTWARE));
        std::printf("Adapter %ls\n",a.Description);
        OK(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device)));
        D3D12_COMMAND_QUEUE_DESC q{};
        OK(device->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)));
        OK(device->CreateCommandAllocator(q.Type,IID_PPV_ARGS(&allocator)));
        OK(device->CreateCommandList(0,q.Type,allocator.Get(),nullptr,IID_PPV_ARGS(&list)));
        OK(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)));
    }
    void Finish() {
        OK(list->Close());
        ID3D12CommandList* batch[]{list.Get()};
        queue->ExecuteCommandLists(1,batch);
        OK(queue->Signal(fence.Get(),++serial));
        OK(fence->SetEventOnCompletion(serial,nullptr));
        OK(device->GetDeviceRemovedReason());
        OK(allocator->Reset()); OK(list->Reset(allocator.Get(),nullptr));
    }
};

// Match recorded newtex counts and aggregate additional upload bytes in Canals
// capture 7. The specific BC1/BC3 mip layouts are representative, not captured.
static const auto a=DXGI_FORMAT_BC1_UNORM, b=DXGI_FORMAT_BC3_UNORM;
static const std::vector<std::vector<D3D12_RESOURCE_DESC>> bursts={
    {Texture(64,64,5,b),Texture(64,64,5,b),Texture(64,64,5,b),Texture(64,64,5,b),Texture(64,128,6,a),Texture(64,128,6,a)},
    {Texture(32,32,4,b)}, {Texture(32,32,4,b)}, {Texture(128,128,6,b)}, {Texture(64,64,5,b)},
    {Texture(32,32,4,a),Texture(64,32,5,b),Texture(64,64,5,b),Texture(64,64,5,b),Texture(128,128,6,a),Texture(128,128,6,a),Texture(128,64,6,b)},
    {Texture(32,32,4,a),Texture(64,64,5,a),Texture(64,64,5,a)},
    {Texture(16,16,3,a),Texture(16,16,3,a),Texture(128,64,6,b),Texture(128,64,6,b),Texture(128,64,6,b),Texture(128,64,6,b),Texture(128,128,6,a)},
    {Texture(128,64,6,b)}
};
static void Bench(Gpu& gpu) {
    using Clock=std::chrono::steady_clock;
    for (int i=-4;i<40;++i) {
        const bool placed=(i&3)==1 || (i&3)==2;
        Pool pool;
        std::array<ComPtr<ID3D12Resource>,28> keep;
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_DEFAULT;
        int total=0;
        if (i>=0) std::printf("%s",placed?"placed":"committed");
        for (const auto& burst:bursts) {
            const auto t=Clock::now();
            for (const auto& d:burst) {
                auto& r=keep.at(total++);
                if (placed) { CHECK(pool.Place(gpu.device.Get(),gpu.list.Get(),d,r)); }
                else { OK(gpu.device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&r))); }
            }
            const auto us=std::chrono::duration<double,std::micro>(Clock::now()-t).count();
            if(i>=0) std::printf(" %.2f",us);
        }
        CHECK(total==28);
        if(i>=0) std::puts("");
        gpu.Finish();
    }
}

static ComPtr<ID3D12Resource> Buffer(Gpu& gpu, UINT64 bytes, bool upload) {
    D3D12_HEAP_PROPERTIES h{};
    h.Type=upload?D3D12_HEAP_TYPE_UPLOAD:D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC d{};
    d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER; d.Width=bytes;
    d.Height=d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;
    d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> r;
    OK(gpu.device->CreateCommittedResource(&h,D3D12_HEAP_FLAG_NONE,&d,
        upload?D3D12_RESOURCE_STATE_GENERIC_READ:D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&r)));
    return r;
}

static void Verify(Gpu& gpu, bool warm) {
    Pool pool;
    Pool::Retired retired;
    std::vector<ComPtr<ID3D12Resource>> images;
    std::vector<D3D12_RESOURCE_DESC> descs;
    CHECK(!pool.Warm(nullptr) && !pool.Remaining());
    if(warm) {
        CHECK(pool.Warm(gpu.device.Get()));
        CHECK(!pool.Warm(gpu.device.Get()) && pool.Remaining()==224);
        // The 14 pre-blast BC3s, then both common 128x128 entry formats.
        // One more BC1 than reserved must take the normal allocation path.
        descs.insert(descs.end(),5,Texture(64,32,1,b));
        descs.insert(descs.end(),3,Texture(16,32,1,b));
        descs.insert(descs.end(),2,Texture(8,32,1,b));
        descs.push_back(Texture(64,64,1,b));
        descs.push_back(Texture(256,32,1,b));
        descs.push_back(Texture(32,32,1,b));
        descs.push_back(Texture(8,8,1,b));
        descs.insert(descs.end(),10,Texture(128,128,6,b));
        descs.insert(descs.end(),73,Texture(128,128,6,a));
        descs.push_back(Texture(128,128,5,a));
    } else {
        for(const auto& burst:bursts) for(const auto& d:burst) descs.push_back(d);
        descs.resize(37,Texture(64,64,5,DXGI_FORMAT_R8G8B8A8_UNORM));
    }
    auto place=[&](const D3D12_RESOURCE_DESC& d) {
        return pool.Place(gpu.device.Get(),gpu.list.Get(),d,images.emplace_back());
    };
    auto rejected=[&](const D3D12_RESOURCE_DESC& d) {
        CHECK(!place(d) && !images.back());
        images.pop_back();
    };
    rejected(Texture(256,256,1,DXGI_FORMAT_R8G8B8A8_UNORM));
    auto bad=descs[0]; bad.DepthOrArraySize=6; rejected(bad);
    bad=descs[0]; bad.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE3D; rejected(bad);
    bad=descs.back(); bad.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET; rejected(bad);
    bad=descs.back(); bad.SampleDesc.Count=4; rejected(bad);
    bad=descs.front(); bad.SampleDesc.Quality=1; rejected(bad);

    const size_t placed=descs.size();
    const auto bgra=Texture(128,128,6,DXGI_FORMAT_B8G8R8A8_UNORM);
    auto miss=[&](const D3D12_RESOURCE_DESC& d) {
        ComPtr<ID3D12Resource> image;
        CHECK(!pool.TakeCommitted(d,image) && !image);
    };
    if(warm) {
        miss(descs.front());
        bad=bgra; bad.Width=64; miss(bad);
        bad=bgra; bad.Height=64; miss(bad);
        bad=bgra; bad.MipLevels=5; miss(bad);
        bad=bgra; bad.Format=DXGI_FORMAT_R8G8B8A8_UNORM; miss(bad);
        bad=bgra; bad.DepthOrArraySize=6; miss(bad);
        bad=bgra; bad.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE3D; miss(bad);
        bad=bgra; bad.Alignment=D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT; miss(bad);
        bad=bgra; bad.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR; miss(bad);
        bad=bgra; bad.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET; miss(bad);
        bad=bgra; bad.SampleDesc.Count=4; miss(bad);
        bad=bgra; bad.SampleDesc.Quality=1; miss(bad);
        descs.insert(descs.end(),5,Texture(256,256,7,b));
        descs.push_back(Texture(128,128,1,DXGI_FORMAT_R32G32B32A32_FLOAT));
        descs.insert(descs.end(),6,bgra);
        UINT64 total=0;
        for(size_t i=placed;i<descs.size();++i) {
            const auto bytes=gpu.device->GetResourceAllocationInfo(0,1,&descs[i]).SizeInBytes;
            CHECK(bytes>D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT && bytes<=3*1024*1024);
            total+=bytes;
        }
        CHECK(total<=3*1024*1024);
    } else miss(bgra);

    // Keep first-use copies in flight until all textures have been populated.
    // Read all rows back after crossing the page boundary, then repeat with
    // different contents and the same slots after the fence.
    constexpr UINT64 span=256*1024;
    auto src=Buffer(gpu,descs.size()*span,true);
    auto dst=Buffer(gpu,descs.size()*span,false);
    size_t checked=0;
    for(unsigned pass=0;pass<3;++pass) {
        uint8_t* bytes=nullptr;
        D3D12_RANGE none{};
        OK(src->Map(0,&none,reinterpret_cast<void**>(&bytes)));
        auto pattern=[pass](size_t i){return uint8_t(i*37+(i>>8)+(i>>17)*11+pass*83);};
        for(size_t i=0;i<descs.size()*span;++i)bytes[i]=pattern(i);
        src->Unmap(0,nullptr);
        for(unsigned stage=0;stage<3;++stage) {
            if(stage==2) {
                gpu.Finish();
                OK(dst->Map(0,nullptr,reinterpret_cast<void**>(&bytes)));
            }
            for(size_t i=0;i<descs.size();++i) {
                const auto& desc=descs[i];
                if(!stage){
                    auto slot=place(desc);
                    if(i>=placed) {
                        CHECK(!slot && pool.TakeCommitted(desc,images.back()));
                        CHECK(!pool.TakeCommitted(desc,images.back()));
                    } else {
                        CHECK(slot && std::find(retired.begin(),retired.end(),slot)==retired.end());
                        retired.push_back(slot);
                    }
                    if(!warm) CHECK(slot==i+1);
                    else {
                        const auto actual=images.back()->GetDesc();
                        CHECK(actual.Width==desc.Width && actual.Height==desc.Height &&
                              actual.MipLevels==desc.MipLevels && actual.Format==desc.Format);
                        if(!pass) CHECK(pool.Remaining()==224-std::min<size_t>(96,i+1));
                        else CHECK(pool.Remaining()==128);
                    }
                }
                auto* r=images[i].Get();
                if(stage==1){
                    D3D12_RESOURCE_BARRIER barrier{};
                    barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                    barrier.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                        D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_COPY_SOURCE};
                    gpu.list->ResourceBarrier(1,&barrier);
                }
                D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp[8]{};
                UINT rows[8]{}; UINT64 width[8]{},size=0;
                CHECK(desc.MipLevels<=8);
                gpu.device->GetCopyableFootprints(&desc,0,desc.MipLevels,i*span,fp,rows,width,&size);
                CHECK(size<=span);
                for(unsigned level=0;level<desc.MipLevels;++level) {
                    D3D12_TEXTURE_COPY_LOCATION tex{},buf{};
                    tex.pResource=r; tex.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;tex.SubresourceIndex=level;
                    buf.pResource=stage?dst.Get():src.Get();
                    buf.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; buf.PlacedFootprint=fp[level];
                    if(!stage) gpu.list->CopyTextureRegion(&tex,0,0,0,&buf,nullptr);
                    else if(stage==1) gpu.list->CopyTextureRegion(&buf,0,0,0,&tex,nullptr);
                    else for(unsigned y=0;y<rows[level];++y) {
                        const size_t start=fp[level].Offset+y*fp[level].Footprint.RowPitch;
                        for(size_t x=0;x<width[level];++x)CHECK(bytes[start+x]==pattern(start+x));
                        checked+=width[level];
                    }
                }
            }
        }
        dst->Unmap(0,&none);
        images.clear();
        pool.Reclaim(retired);
        CHECK(retired.empty());
        if(!pass) {
            for(size_t i=placed;i<descs.size();++i) miss(descs[i]);
            descs.resize(placed);
        }
    }
    // Never hand out an occupied slot. On exhaustion the caller can use a
    // committed texture; reclaiming just one slot makes only that one eligible.
    std::array<bool,1025> used{};
    Pool::Slot released=0;
    for(unsigned i=1;i<=1024;++i) {
        const auto slot=place(descs.front());
        CHECK(slot && slot<=1024 && !used[slot]);
        if(!warm) CHECK(slot==i);
        used[slot]=true;
        if(i==38) released=slot;
    }
    CHECK(!pool.Remaining());
    rejected(descs.front());
    gpu.Finish();
    images[37].Reset();
    retired.push_back(released);
    pool.Reclaim(retired);
    CHECK(place(descs.front())==released);
    rejected(descs.front());
    gpu.Finish();
    std::printf("PASS %zu bytes, all mips, reuse after fence, exclusions and capacity (%s)\n",
                checked,warm?"warm":"lazy");
}

int main(int argc,char** argv){
    Gpu gpu(argc>1 && !std::strcmp(argv[1],"warp"));
    Verify(gpu,false);
    Verify(gpu,true);
    if(argc>2) Bench(gpu);
}
