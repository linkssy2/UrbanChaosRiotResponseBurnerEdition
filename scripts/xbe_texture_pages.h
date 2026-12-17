#pragma once
#include <array>
#include <bit>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>
#include <d3d12.h>
#include <wrl/client.h>

namespace uc_texture_pages {
// Small guest texture bursts share a heap. A slot is never recycled on
// eviction itself: queued draws and descriptor tables may still refer to it.
class Pool {
public:
    using Slot = uint16_t; // zero denotes an ordinary committed resource
    using Retired = std::vector<Slot>;
private:
    using Image = Microsoft::WRL::ComPtr<ID3D12Resource>;
    static constexpr uint64_t stride = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;
    static constexpr unsigned per_page = 32;
    struct Page {
        Microsoft::WRL::ComPtr<ID3D12Heap> heap;
        uint32_t free = UINT32_MAX;

        bool Ensure(ID3D12Device* device) {
            if (heap) return true;
            D3D12_HEAP_DESC h{};
            h.SizeInBytes = stride * per_page;
            h.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
            h.Flags = D3D12_HEAP_FLAG_ALLOW_ONLY_NON_RT_DS_TEXTURES;
            return SUCCEEDED(device->CreateHeap(&h, IID_PPV_ARGS(&heap)));
        }
    };
    std::array<Page,32> pages_{}; // at most 64 MiB including the reserve
    bool disabled_ = false;

    // Empty resources only. Counts follow Canals' first three frames and
    // the 14 single-mip BC3 textures streamed shortly before the blast.
    struct Shape {
        uint16_t w,h,mips,count;
        DXGI_FORMAT format;
        D3D12_RESOURCE_DESC Desc() const {
            D3D12_RESOURCE_DESC d{};
            d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
            d.Width=w; d.Height=h; d.MipLevels=mips; d.Format=format;
            d.DepthOrArraySize=1; d.SampleDesc.Count=1;
            return d;
        }
        bool Matches(const D3D12_RESOURCE_DESC& d) const {
            return w==d.Width && h==d.Height && mips==d.MipLevels && format==d.Format;
        }
    };
    static bool Plain2D(const D3D12_RESOURCE_DESC& d) {
        return d.Dimension==D3D12_RESOURCE_DIMENSION_TEXTURE2D && d.DepthOrArraySize==1 &&
            d.SampleDesc.Count==1 && !d.SampleDesc.Quality && d.Flags==D3D12_RESOURCE_FLAG_NONE &&
            !d.Alignment && d.Layout==D3D12_TEXTURE_LAYOUT_UNKNOWN;
    }
    static constexpr auto bc1=DXGI_FORMAT_BC1_UNORM, bc3=DXGI_FORMAT_BC3_UNORM;
    static constexpr Shape plan[] = {
        {128,128,6,72,bc1}, { 64,128,6,20,bc1}, { 64, 64,5,16,bc1}, { 32, 64,5, 8,bc1},
        {256,256,7, 8,bc1}, {128, 64,6, 8,bc1}, { 32, 32,4, 7,bc1}, {128, 32,6, 5,bc1},
        { 64, 32,5, 5,bc1}, { 16,128,6, 5,bc1}, { 64, 16,5, 4,bc1}, {128, 16,6, 4,bc1},
        { 32,128,6, 3,bc1}, {256,128,7, 3,bc1}, { 16, 64,5, 3,bc1}, {  8,128,6, 3,bc1},
        { 16, 16,3, 2,bc1}, { 32,256,7, 2,bc1}, {256, 32,7, 2,bc1}, {256, 64,7, 1,bc1},
        { 16, 32,4, 1,bc1}, { 32, 16,4, 1,bc1},
        { 64, 64,5,12,bc3}, {128,128,6,10,bc3}, {128, 32,6, 2,bc3}, { 32, 64,5, 1,bc3},
        {128, 64,6, 1,bc3}, { 16, 16,3, 1,bc3},
        { 64, 32,1, 5,bc3}, { 16, 32,1, 3,bc3}, {  8, 32,1, 2,bc3}, { 64, 64,1, 1,bc3},
        {256, 32,1, 1,bc3}, { 32, 32,1, 1,bc3}, {  8,  8,1, 1,bc3},
    };
    std::array<Image,224> reserve_{};
    std::array<uint16_t,std::size(plan)> left_{};
    unsigned remaining_=0;

    // Separate one-shot reserve for common images larger than a page slot.
    static constexpr Shape large[] = {
        {128,128,6,6,DXGI_FORMAT_B8G8R8A8_UNORM}, {256,256,7,5,bc3},
        {128,128,1,1,DXGI_FORMAT_R32G32B32A32_FLOAT},
    };
    static constexpr size_t committed_count=[] {
        size_t count=0;
        for (const auto& s:large) count+=s.count;
        return count;
    }();
    static_assert(committed_count<=12);
    std::array<Image,committed_count> committed_{};

    void WarmCommitted(ID3D12Device* device) {
        D3D12_HEAP_PROPERTIES hp{};
        hp.Type=D3D12_HEAP_TYPE_DEFAULT;
        uint64_t budget=3*1024*1024;
        size_t n=0;
        for (const auto& s:large) {
            const auto d=s.Desc();
            const auto bytes=device->GetResourceAllocationInfo(0,1,&d).SizeInBytes;
            if (bytes<=stride || bytes>budget/s.count) return;
            for (unsigned j=0;j<s.count;++j) {
                if (FAILED(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&d,
                        D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&committed_[n])))) return;
                ++n;
                budget-=bytes;
            }
        }
    }

    static bool Fits(ID3D12Device* device, const D3D12_RESOURCE_DESC& desc) {
        const auto info = device->GetResourceAllocationInfo(0, 1, &desc);
        return info.SizeInBytes && info.SizeInBytes <= stride && info.Alignment == stride;
    }

    Slot Allocate(ID3D12Device* device, const D3D12_RESOURCE_DESC& desc, Image& out) {
        for (unsigned i=0; i<pages_.size(); ++i) {
            auto& page = pages_[i];
            if (!page.free) continue;
            if (!page.Ensure(device)) {
                disabled_ = true;
                return 0;
            }
            const unsigned bit = std::countr_zero(page.free);
            if (FAILED(device->CreatePlacedResource(page.heap.Get(), bit*stride, &desc,
                    D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&out)))) {
                disabled_ = true;
                return 0;
            }
            page.free &= ~(1u << bit);
            return Slot(1 + i*per_page + bit);
        }
        return 0;
    }

    Slot Take(const D3D12_RESOURCE_DESC& d, Image& out) {
        if (!remaining_) return 0;
        unsigned start=0;
        for (size_t i=0;i<std::size(plan);++i) {
            const auto& s=plan[i];
            if (left_[i] && s.Matches(d)) {
                const unsigned n=start + --left_[i];
                out=std::move(reserve_[n]);
                --remaining_;
                return Slot(n+1);
            }
            start+=s.count;
        }
        return 0;
    }

public:
    unsigned Remaining() const { return remaining_; }

    // Transactional startup: unsupported layouts or insufficient memory leave
    // the lazy pool untouched. No command list references a reserved image.
    bool Warm(ID3D12Device* device) {
        if (!device || disabled_ || pages_[0].heap) return false;
        Pool fresh;
        for (size_t i=0;i<std::size(plan);++i) {
            const auto& s=plan[i];
            const auto d=s.Desc();
            if (!Fits(device,d)) return false;
            fresh.left_[i]=s.count;
            for (unsigned j=0;j<s.count;++j) {
                const unsigned n=fresh.remaining_++;
                if (n>=fresh.reserve_.size() || fresh.Allocate(device,d,fresh.reserve_[n])!=n+1) return false;
            }
        }
        // Canals streams past slot 320 during the blast. Warm the backing
        // heaps through slot 352 (22 MiB total), leaving spare slots free.
        // A failed speculative allocation can still be retried on demand.
        for (unsigned i=0; i<11; ++i)
            if (!fresh.pages_[i].Ensure(device)) break;
        fresh.WarmCommitted(device); // optional, independent of the placed pool
        *this=std::move(fresh);
        return true;
    }

    bool TakeCommitted(const D3D12_RESOURCE_DESC& desc, Image& out) {
        if (out || !Plain2D(desc)) return false;
        size_t start=0;
        for (const auto& s:large) {
            if (s.Matches(desc)) {
                for (size_t i=start;i<start+s.count;++i) if (committed_[i]) {
                    out=std::move(committed_[i]);
                    return true;
                }
                return false;
            }
            start+=s.count;
        }
        return false;
    }

    Slot Place(ID3D12Device* device, ID3D12GraphicsCommandList* list,
               const D3D12_RESOURCE_DESC& desc, Image& out) {
        if (disabled_ || out || !Plain2D(desc) || desc.Width > 256 || desc.Height > 256 ||
            !desc.Width || !desc.Height) return 0;
        Slot slot=Take(desc,out);
        if (!slot) {
            if (!Fits(device,desc)) return 0;
            slot=Allocate(device,desc,out);
            // A different level can still use all 1024 slots. Only unissued
            // images may be discarded here without waiting on a frame fence.
            if (!slot && !disabled_ && remaining_) {
                for (size_t n=0;n<reserve_.size();++n) if (reserve_[n]) {
                    reserve_[n].Reset();
                    pages_[n/per_page].free |= 1u << (n%per_page);
                }
                remaining_=0;
                slot=Allocate(device,desc,out);
            }
        }
        if (!slot) return 0;
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_ALIASING;
        barrier.Aliasing.pResourceAfter = out.Get();
        list->ResourceBarrier(1, &barrier);
        return slot;
    }

    void Reclaim(Retired& retired) {
        for (unsigned id : retired) {
            const unsigned n = id-1;
            pages_[n/per_page].free |= 1u << (n%per_page);
        }
        retired.clear();
    }
};
}
