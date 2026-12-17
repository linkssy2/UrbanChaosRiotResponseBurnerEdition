#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

using Microsoft::WRL::ComPtr;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

// Keep the production allocation and ownership code. Only the input state and
// failure injection live in the fixture. All successful allocations are real.
constexpr DXGI_FORMAT kBgra = DXGI_FORMAT_B8G8R8A8_UNORM;
namespace mem { constexpr uint32_t VirtualFromPhysical(uint32_t offset) { return 0x80000000u + offset; } }
struct Surface { uint32_t data = 0; };
struct Target {
    ComPtr<ID3D12Resource> res;
    uint32_t data = mem::VirtualFromPhysical(0);
    uint32_t samples = 0;
    bool depth = true;
    uint32_t gw = 32, gh = 32, w = 0, h = 0;
    D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_COMMON;
    DXGI_FORMAT fmt = DXGI_FORMAT_B8G8R8A8_UNORM;
};
struct Extension {
    void MakeTarget(const Surface&, bool, uint32_t, uint32_t, float&, DXGI_FORMAT&) {}
};
struct Device {
    ComPtr<ID3D12Device> real;
    Device* operator->() { return this; }
    unsigned calls = 0, fail = 0;
    uint64_t bytes = 0;
    bool oversized = false;
    HRESULT error = E_FAIL;
    D3D12_RESOURCE_ALLOCATION_INFO GetResourceAllocationInfo(UINT mask, UINT n, const D3D12_RESOURCE_DESC* d) {
        auto a = real->GetResourceAllocationInfo(mask, n, d);
        if (oversized) a.SizeInBytes = (32ull << 20) + 1;
        bytes += a.SizeInBytes;
        return a;
    }
    HRESULT CreateCommittedResource(const D3D12_HEAP_PROPERTIES* hp, D3D12_HEAP_FLAGS flags,
            const D3D12_RESOURCE_DESC* d, D3D12_RESOURCE_STATES state, const D3D12_CLEAR_VALUE* clear,
            REFIID iid, void** result) {
        CHECK(hp->Type == D3D12_HEAP_TYPE_DEFAULT && flags == D3D12_HEAP_FLAG_NONE);
        if (d->Format == DXGI_FORMAT_R24G8_TYPELESS) {
            CHECK(d->Flags == D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL && state == D3D12_RESOURCE_STATE_DEPTH_WRITE);
            CHECK(clear->Format == DXGI_FORMAT_D24_UNORM_S8_UINT && clear->DepthStencil.Depth == 1 &&
                  clear->DepthStencil.Stencil == 0);
        }
        if (++calls == fail) return error;
        return real->CreateCommittedResource(hp, flags, d, state, clear, iid, result);
    }
};
struct D3D12Backend {
    Device dev_;
    ComPtr<ID3D12Resource> front_source_;
    Extension* ext_ = nullptr;
    float scale_ = 3;
    ComPtr<ID3D12Resource> fog_reserve_;
    uint32_t samples = 1;
    uint32_t DesiredSamples(const Target&) const { return samples; }
// PRODUCTION_FIELDS
};

// PRODUCTION_METHODS

int main(int argc, char** argv) {
    const bool hardware = argc == 2 && std::strcmp(argv[1], "--hardware") == 0;
    CHECK(hardware || argc == 1);
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter1> adapter;
    CHECK(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))));
    if (hardware) CHECK(SUCCEEDED(factory->EnumAdapters1(0, &adapter)));
    else CHECK(SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))));
    DXGI_ADAPTER_DESC1 info{};
    CHECK(SUCCEEDED(adapter->GetDesc1(&info)));
    CHECK(!hardware || !(info.Flags & DXGI_ADAPTER_FLAG_SOFTWARE));
    D3D12Backend b;
    auto& d = b.dev_;
    CHECK(SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&d.real))));

    Extension extension;
    b.ext_ = &extension;
    b.WarmShadowDepths();
    b.ext_ = nullptr;
    b.scale_ = 4;
    b.WarmShadowDepths();
    b.scale_ = .5f;
    b.WarmShadowDepths();
    b.scale_ = 3;
    b.samples = 4;
    b.WarmShadowDepths();
    b.samples = 1;
    d.oversized = true;
    b.WarmShadowDepths();
    CHECK(!d.calls && !b.DropShadowDepths());
    d.oversized = false;
    d.fail = 3;
    b.WarmShadowDepths();
    CHECK(d.calls == 3 && !b.DropShadowDepths());
    Target fallback;
    CHECK(b.CreateTargetResource(fallback, {}) && d.calls == 4);

    d.calls = d.fail = 0;
    d.bytes = 0;
    b.WarmShadowDepths();
    CHECK(d.calls == 96 && d.bytes && d.bytes <= (32ull << 20));
    const auto bytes = d.bytes;
    for (uint32_t side : {32u,64u,128u,256u}) {
        Target color;
        color.depth = false;
        color.gw = color.gh = side;
        CHECK(b.CreateTargetResource(color, {}) && d.calls == 96 && color.res);
        const auto desc = color.res->GetDesc();
        CHECK(desc.Format == kBgra && desc.Width == 3*side && desc.Height == desc.Width);
        CHECK(desc.Flags == D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET && desc.SampleDesc.Count == 1);
    }
    auto bypass = [&](uint32_t w, uint32_t h, bool depth) {
        Target t;
        t.gw = w; t.gh = h; t.depth = depth;
        d.fail = d.calls + 1;
        CHECK(!b.CreateTargetResource(t, {}) && !t.res && d.calls == d.fail);
    };
    bypass(32, 32, false);
    bypass(32, 64, true);
    bypass(48, 48, true);
    b.samples = 4; bypass(32, 32, true); b.samples = 1;
    b.ext_ = &extension; bypass(32, 32, true); b.ext_ = nullptr;
    b.scale_ = 2; bypass(32, 32, true); b.scale_ = 3;

    std::array<Target, 92> targets;
    size_t used = 0;
    constexpr std::pair<unsigned,unsigned> tiers[] = {{256,4}, {128,8}, {64,16}, {32,64}};
    for (auto [side, count] : tiers) {
        const auto before = d.calls;
        for (unsigned i = 0; i < count; ++i) {
            auto& t = targets.at(used);
            t.gw = t.gh = side;
            CHECK(b.CreateTargetResource(t, {}) && d.calls == before && t.res);
            for (size_t j = 0; j < used; ++j) CHECK(targets[j].res.Get() != t.res.Get());
            const auto desc = t.res->GetDesc();
            CHECK(t.samples == 1 && t.state == D3D12_RESOURCE_STATE_DEPTH_WRITE && t.w == side * 3 && t.h == t.w);
            CHECK(desc.Width == t.w && desc.Height == t.h && desc.MipLevels == 1 && desc.DepthOrArraySize == 1);
            CHECK(desc.Format == DXGI_FORMAT_R24G8_TYPELESS && desc.Flags == D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);
            CHECK(desc.SampleDesc.Count == 1 && desc.SampleDesc.Quality == 0);
            ++used;
        }
        Target extra;
        extra.gw = extra.gh = side;
        CHECK(b.CreateTargetResource(extra, {}) && d.calls == before + 1);
    }
    CHECK(used == 92 && !b.DropShadowDepths());
    // Alternate the guest's scratch address between shadow sizes. Every
    // attachment gets a fresh Target, but the allocation survives the swap.
    Target scratch;
    scratch.depth = false;
    CHECK(b.CreateTargetResource(scratch, {}));
    b.front_source_ = scratch.res;
    b.KeepShadowColor(scratch);
    b.front_source_.Reset();
    b.ext_ = &extension; b.KeepShadowColor(scratch); b.ext_ = nullptr;
    for (unsigned i = 0; i < 7; ++i) {
        auto wrong = scratch;
        if (i == 0) wrong.data += 4;
        if (i == 1) wrong.depth = true;
        if (i == 2) wrong.samples = 4;
        if (i == 3) wrong.fmt = DXGI_FORMAT_R8G8B8A8_UNORM;
        if (i == 4) wrong.state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        if (i == 5) ++wrong.h;
        if (i == 6) ++wrong.gh;
        b.KeepShadowColor(wrong);
    }
    CHECK(!b.DropShadowDepths());
    b.KeepShadowColor(scratch);
    Target miss;
    miss.depth = false;
    d.fail = d.calls + 1;
    CHECK(!b.CreateTargetResource(miss, Surface{4}) && d.calls == d.fail);
    b.scale_ = 2; bypass(32, 32, false); b.scale_ = 3;
    b.samples = 4; bypass(32, 32, false); b.samples = 1;
    b.ext_ = &extension; bypass(32, 32, false); b.ext_ = nullptr;
    Target other;
    other.depth = false;
    other.gw = other.gh = 64;
    CHECK(b.CreateTargetResource(other, {}));
    b.KeepShadowColor(other);
    const auto calls = d.calls;
    for (unsigned i = 0; i < 32; ++i) {
        Target next;
        next.depth = false;
        next.gw = next.gh = (i & 1) ? 64 : 32;
        CHECK(b.CreateTargetResource(next, {}) && d.calls == calls);
        CHECK(next.res.Get() == ((i & 1) ? other.res.Get() : scratch.res.Get()));
        CHECK(next.state == D3D12_RESOURCE_STATE_RENDER_TARGET && next.samples == 1);
        if (i < 30) b.KeepShadowColor(next);
    }
    CHECK(!b.DropShadowDepths());
    b.KeepShadowColor(other);
    CHECK(b.DropShadowDepths() && !b.DropShadowDepths());
    targets = {};
    b.WarmShadowDepths();
    Target taken;
    CHECK(b.CreateTargetResource(taken, {}));
    d.fail = d.calls + 1;
    d.error = E_OUTOFMEMORY;
    b.fog_reserve_ = taken.res;
    Target color;
    color.depth = false;
    CHECK(b.CreateTargetResource(color, Surface{4}) && d.calls == d.fail + 1 && !b.DropShadowDepths());
    CHECK(!b.fog_reserve_);
    CHECK(taken.res->GetDesc().Width == 96 && SUCCEEDED(d.real->GetDeviceRemovedReason()));
    for (const float scale : {1.0f, 1.5f, 2.0f}) {
        d.calls = d.fail = 0;
        d.bytes = 0;
        b.scale_ = scale;
        b.WarmShadowDepths();
        CHECK(d.calls == 96 && d.bytes && d.bytes <= (32ull << 20));
        for (const auto& tier : tiers) {
            const auto side = tier.first;
            Target t;
            t.gw = t.gh = side;
            CHECK(b.CreateTargetResource(t, {}) && d.calls == 96 && t.res);
            const auto width = uint32_t(std::lround(side * scale));
            CHECK(t.res->GetDesc().Width == width && t.res->GetDesc().Height == width);
        }
        CHECK(b.DropShadowDepths() && !b.DropShadowDepths());
    }
    std::printf("PASS %ls: 92 unique shadow depths + 4 colors, %llu bytes at 3x, 32 scratch swaps, 1/1.5/2/3x, guard and pressure fallback\n",
                info.Description, static_cast<unsigned long long>(bytes));
}
