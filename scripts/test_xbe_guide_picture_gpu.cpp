// Actual D3D12 upload/readback; synthetic RGBA only, no window or game assets.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>
using Microsoft::WRL::ComPtr;
static unsigned checks;
#define CHECK(x) do{++checks;if(!(x)){std::fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);std::abort();}}while(0)
static void Hr(HRESULT hr){if(FAILED(hr)){std::fprintf(stderr,"HRESULT %08X\n",unsigned(hr));std::abort();}}
static constexpr unsigned kFrames=3;
struct Tex {ComPtr<ID3D12Resource> res;DXGI_FORMAT fmt=DXGI_FORMAT_UNKNOWN;uint32_t levels=1;};
static D3D12_RESOURCE_DESC Texture2DDesc(DXGI_FORMAT format,uint64_t width,uint32_t height){
    D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;d.Width=width;d.Height=height;
    d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;d.Format=format;return d;
}
static D3D12_RESOURCE_DESC Buffer(uint64_t bytes){auto d=Texture2DDesc(DXGI_FORMAT_UNKNOWN,bytes,1);
    d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;return d;}
class D3D12Backend {
public:
    ComPtr<ID3D12Device> dev_;ComPtr<ID3D12GraphicsCommandList> cl_;
    ComPtr<ID3D12CommandAllocator> allocator;ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Fence> fence;ComPtr<ID3D12InfoQueue> messages;ComPtr<ID3D12DescriptorHeap> ui_heap_;
    struct Frame {/* FRAME_PICTURE_FIELDS */};
    std::array<Frame,kFrames> frames_;uint64_t frame_=0,serial=0;UINT srv_inc_=0;HANDLE event=nullptr;
    std::vector<ComPtr<ID3D12Resource>> uploads;
    struct Alloc {uint8_t* cpu;uint64_t off;ID3D12Resource* res;};
    Frame& CurrentFrame(){return frames_[frame_%kFrames];}
    D3D12_CPU_DESCRIPTOR_HANDLE Cpu(ID3D12DescriptorHeap* h,uint32_t i,uint32_t inc){auto v=h->GetCPUDescriptorHandleForHeapStart();v.ptr+=size_t(i)*inc;return v;}
    D3D12_GPU_DESCRIPTOR_HANDLE Gpu(ID3D12DescriptorHeap* h,uint32_t i,uint32_t inc){auto v=h->GetGPUDescriptorHandleForHeapStart();v.ptr+=uint64_t(i)*inc;return v;}
    explicit D3D12Backend(bool warp){
        ComPtr<ID3D12Debug> debug;if(SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug))))debug->EnableDebugLayer();
        ComPtr<IDXGIFactory4> factory;Hr(CreateDXGIFactory2(0,IID_PPV_ARGS(&factory)));
        ComPtr<IDXGIAdapter> adapter;if(warp)Hr(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter)));
        Hr(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&dev_)));dev_.As(&messages);
        D3D12_COMMAND_QUEUE_DESC q{};Hr(dev_->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)));
        Hr(dev_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)));
        Hr(dev_->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&cl_)));Hr(cl_->Close());
        Hr(dev_->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)));event=CreateEventW(nullptr,FALSE,FALSE,nullptr);CHECK(event);
        D3D12_DESCRIPTOR_HEAP_DESC heap{};heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;heap.NumDescriptors=1+kFrames;heap.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        Hr(dev_->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&ui_heap_)));srv_inc_=dev_->GetDescriptorHandleIncrementSize(heap.Type);
        std::printf("Guide picture GPU: %s debug=%u\n",warp?"WARP":"hardware",unsigned(bool(debug)));
    }
    ~D3D12Backend(){CloseHandle(event);}
    ComPtr<ID3D12Resource> Resource(const D3D12_RESOURCE_DESC& d,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state){
        D3D12_HEAP_PROPERTIES heap{type};ComPtr<ID3D12Resource> r;
        Hr(dev_->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&d,state,nullptr,IID_PPV_ARGS(&r)));return r;
    }
    Alloc Upload(uint64_t bytes,uint64_t){auto r=Resource(Buffer(bytes),D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ);
        void* p;Hr(r->Map(0,nullptr,&p));auto* raw=r.Get();uploads.push_back(std::move(r));return{static_cast<uint8_t*>(p),0,raw};}
    void Transition(ID3D12Resource* r,D3D12_RESOURCE_STATES& state,D3D12_RESOURCE_STATES next){
        if(state==next)return;D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,state,next};cl_->ResourceBarrier(1,&b);state=next;
    }
    void UploadTextureLevel(Tex&,uint32_t,uint32_t,const std::vector<uint8_t>&,uint32_t);
    uint64_t GuidePicture(const uint8_t*,size_t,uint64_t);
    void Begin(){Hr(allocator->Reset());Hr(cl_->Reset(allocator.Get(),nullptr));CurrentFrame().guide_picture_used=false;}
    void Finish(){Hr(cl_->Close());ID3D12CommandList* lists[]={cl_.Get()};queue->ExecuteCommandLists(1,lists);
        Hr(queue->Signal(fence.Get(),++serial));Hr(fence->SetEventOnCompletion(serial,event));CHECK(WaitForSingleObject(event,30000)==WAIT_OBJECT_0);
        if(messages){for(UINT64 i=0;i<messages->GetNumStoredMessages();++i){SIZE_T n=0;Hr(messages->GetMessage(i,nullptr,&n));
            std::vector<uint8_t> storage(n);auto* m=reinterpret_cast<D3D12_MESSAGE*>(storage.data());Hr(messages->GetMessage(i,m,&n));
            if(m->Severity<=D3D12_MESSAGE_SEVERITY_WARNING)std::fprintf(stderr,"D3D12: %s\n",m->pDescription);
            CHECK(m->Severity>D3D12_MESSAGE_SEVERITY_ERROR);}messages->ClearStoredMessages();}
        uploads.clear();
    }
    void Pixels(const std::vector<uint8_t>& expected){
        auto* image=CurrentFrame().guide_picture.res.Get();auto desc=image->GetDesc();
        CHECK(desc.Format==DXGI_FORMAT_R8G8B8A8_UNORM&&desc.Width==64&&desc.Height==64);
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp{};UINT64 bytes=0;dev_->GetCopyableFootprints(&desc,0,1,0,&fp,nullptr,nullptr,&bytes);
        auto readback=Resource(Buffer(bytes),D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
        auto state=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;Transition(image,state,D3D12_RESOURCE_STATE_COPY_SOURCE);
        D3D12_TEXTURE_COPY_LOCATION src{image,D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX},dst{readback.Get(),D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};dst.PlacedFootprint=fp;
        cl_->CopyTextureRegion(&dst,0,0,0,&src,nullptr);Transition(image,state,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);Finish();
        void* mapped;Hr(readback->Map(0,nullptr,&mapped));
        for(unsigned y=0;y<64;++y)CHECK(!std::memcmp(static_cast<uint8_t*>(mapped)+fp.Offset+y*fp.Footprint.RowPitch,expected.data()+y*256,256));
        readback->Unmap(0,nullptr);
    }
};
namespace gpu {static thread_local D3D12Backend* guide_picture_backend=nullptr;}
/* PRODUCTION_PICTURE_METHODS */
/* PRODUCTION_PICTURE_EXPORT */
int main(int argc,char**){std::setvbuf(stdout,nullptr,_IONBF,0);D3D12Backend b(argc>1);
    std::vector<uint8_t> rgba(16384);for(size_t i=0;i<rgba.size();++i)rgba[i]=uint8_t(i*17+i/256);
    CHECK(!TrialGuidePictureTexture(rgba.data(),rgba.size(),1));gpu::guide_picture_backend=&b;
    std::array<uint64_t,kFrames> handles{};
    for(unsigned f=0;f<6;++f){b.frame_=f;b.Begin();
        CHECK(!TrialGuidePictureTexture(nullptr,rgba.size(),1)&&!TrialGuidePictureTexture(rgba.data(),rgba.size()-1,1)&&!TrialGuidePictureTexture(rgba.data(),rgba.size(),0));
        const uint64_t revision=f<3?1:2;auto handle=TrialGuidePictureTexture(rgba.data(),rgba.size(),revision);CHECK(handle);
        CHECK(handle==b.Gpu(b.ui_heap_.Get(),1+f%kFrames,b.srv_inc_).ptr);
        auto* retained=b.CurrentFrame().guide_picture.res.Get();
        CHECK(TrialGuidePictureTexture(rgba.data(),rgba.size(),revision)==handle&&b.CurrentFrame().guide_picture.res.Get()==retained);
        CHECK(!TrialGuidePictureTexture(rgba.data(),rgba.size(),revision+1)&&b.CurrentFrame().guide_picture.res.Get()==retained);
        if(f<3)handles[f]=handle;else CHECK(handle==handles[f%3]);
        b.Pixels(rgba);if(f==2)for(auto& v:rgba)v^=0xa5;
    }
    CHECK(handles[0]!=handles[1]&&handles[1]!=handles[2]);gpu::guide_picture_backend=nullptr;
    CHECK(!TrialGuidePictureTexture(rgba.data(),rgba.size(),3));
    std::printf("PASS %u Guide picture GPU checks: RGBA/alpha readback, frame slots, revisions, same-frame immutability and closed-render rejection\n",checks);
}
