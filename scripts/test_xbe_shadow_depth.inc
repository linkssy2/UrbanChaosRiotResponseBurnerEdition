// Included inside pipeline_test. Count actual calls to the renderer's hash.
static void CheckPixelHashes(D3D12Backend& backend) {
    PixelKey pk{};
    auto& cache=backend.pixel_hash_;
    auto check=[&] {
        const auto expected=Hash(&pk,sizeof(pk));
        const auto before=hash_calls;
        CHECK(cache.Get(pk)==expected);
        CHECK(cache.Get(pk)==expected);
        CHECK(hash_calls==before+1);
    };
    check();
    pk.programmable=1; check();
    pk.ff[2][6]=19; check();
    pk.tex[3].flags=8; check();
    pk.quad=1; check();
    const auto expected=Hash(&pk,sizeof(pk));
    const auto before=hash_calls;
    CHECK(cache.Get(pk)==expected);
    CHECK(hash_calls==before);
    D3D12Backend other;
    CHECK(other.pixel_hash_.Get(pk)==expected);
    CHECK(hash_calls==before+1);
}

// Exercise the seeded position-only draw with
// its dummy color target still attached. Both copies use identical geometry.
static void CheckShadowDepth(D3D12Backend& backend, const PsoKey& state) {
    CHECK(state.vs == 0xf506f535956e266aULL && state.ps == 0xc435c2ffd9c7733aULL);
    CHECK(state.samples == 1 && state.has_rt && state.has_ds && !state.wmask);
    CHECK(state.zen && state.zwrite && !state.sten && state.regs == 1 && state.elements[0] == 6);
    auto* vs = backend.blobs_.at(state.vs).Get();
    PsoKey depthOnly{};
    std::memcpy(&depthOnly, &state, sizeof(state));
    depthOnly.ps = 0;
    ID3D12PipelineState* pipelines[] = {
        backend.EnsurePipeline(state, vs, backend.blobs_.at(state.ps).Get()),
        backend.EnsurePipeline(depthOnly, vs, nullptr, true)
    };
    CHECK(pipelines[0] && pipelines[1] && pipelines[0] != pipelines[1]);
    auto& cache=backend.shadow_depth_hash_;
    cache={};
    decltype(backend.psos_) missing;
    const auto expected=Hash(&depthOnly,sizeof(depthOnly));
    const auto before=hash_calls;
    CHECK(!FindShadowDepth(missing,state,cache,true,false,false));
    CHECK(FindShadowDepth(backend.psos_,state,cache,true,false,false)==pipelines[1]);
    CHECK(!FindShadowDepth(missing,state,cache,true,false,false));
    CHECK(hash_calls==before+1 && cache.value==expected);
    PsoKey changed;
    std::memcpy(&changed,&state,sizeof(state));
    changed.zbias^=1;
    CHECK(!FindShadowDepth(backend.psos_,changed,cache,true,false,false));
    CHECK(!FindShadowDepth(backend.psos_,changed,cache,true,false,false));
    CHECK(FindShadowDepth(backend.psos_,state,cache,true,false,false)==pipelines[1]);
    CHECK(hash_calls==before+3);
    auto* device = backend.dev_.Get();
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    D3D12_COMMAND_QUEUE_DESC q{};
    CHECK(SUCCEEDED(device->CreateCommandQueue(&q, IID_PPV_ARGS(&queue))));
    CHECK(SUCCEEDED(device->CreateCommandAllocator(q.Type, IID_PPV_ARGS(&allocator))));
    CHECK(SUCCEEDED(device->CreateCommandList(0, q.Type, allocator.Get(), nullptr, IID_PPV_ARGS(&list))));
    auto resource = [&](const D3D12_RESOURCE_DESC& d, D3D12_HEAP_TYPE heap, D3D12_RESOURCE_STATES initial) {
        D3D12_HEAP_PROPERTIES hp{heap};
        ComPtr<ID3D12Resource> r;
        CHECK(SUCCEEDED(device->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d,
            initial, nullptr, IID_PPV_ARGS(&r))));
        return r;
    };
    auto heap = [&](D3D12_DESCRIPTOR_HEAP_TYPE type) {
        D3D12_DESCRIPTOR_HEAP_DESC desc{type, 1};
        ComPtr<ID3D12DescriptorHeap> result;
        CHECK(SUCCEEDED(device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&result))));
        return result;
    };
    constexpr UINT side = 64;
    D3D12_RESOURCE_DESC tex{};
    tex.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    tex.Width = tex.Height = side;
    tex.DepthOrArraySize = tex.MipLevels = tex.SampleDesc.Count = 1;
    tex.Format = DXGI_FORMAT(state.rtfmt);
    tex.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    auto color = resource(tex, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_RENDER_TARGET);
    auto rtvHeap = heap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    auto rtv = rtvHeap->GetCPUDescriptorHandleForHeapStart();
    device->CreateRenderTargetView(color.Get(), nullptr, rtv);
    tex.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    tex.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    auto depth = resource(tex, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    auto dsvHeap = heap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
    auto dsv = dsvHeap->GetCPUDescriptorHandleForHeapStart();
    device->CreateDepthStencilView(depth.Get(), nullptr, dsv);
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp[2]{};
    UINT rows[2]{};
    UINT64 rowBytes[2]{}, bytes = 0;
    device->GetCopyableFootprints(&tex, 0, 2, 0, fp, rows, rowBytes, &bytes);
    CHECK(rows[0] == side && rows[1] == side && rowBytes[0] == side * 4);
    CHECK(rowBytes[1] == side || rowBytes[1] == side * 4);
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Height = buffer.DepthOrArraySize = buffer.MipLevels = buffer.SampleDesc.Count = 1;
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    buffer.Width = bytes;
    ComPtr<ID3D12Resource> read[2];
    for (auto& rb : read) rb = resource(buffer, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);

    // b0 is 192 float4s. The program transforms ATTR0 by c104..107, then c58/59.
    // b1 starts with surf, fogp, fogcolor and misc. misc.y = ALWAYS - 1.
    constexpr UINT dc = 192 * 16, vb = dc + 4096;
    constexpr UINT sparse = vb + 256;
    buffer.Width = sparse + vb;
    auto upload = resource(buffer, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ);
    float vc[192][4]{}, constants[4][4]{};
    for (unsigned i = 0; i < 4; ++i) vc[104+i][i] = vc[58][i] = 1;
    constants[0][0] = constants[0][1] = float(side);
    constants[0][2] = 1;
    constants[3][1] = float(D3D12_COMPARISON_FUNC_ALWAYS - 1);
    // Both windings survive the test across the observed culling variants.
    const float points[][3] = {
        {6,6,.65f}, {58,6,.65f}, {6,58,.65f},
        {6,6,.65f}, {6,58,.65f}, {58,6,.65f},
        {15,15,.25f}, {52,15,.25f}, {15,52,.25f},
        {15,15,.25f}, {15,52,.25f}, {52,15,.25f}
    };
    void* mapped = nullptr;
    D3D12_RANGE empty{};
    CHECK(SUCCEEDED(upload->Map(0, &empty, &mapped)));
    std::memset(mapped, 0, size_t(buffer.Width));
    std::memcpy(mapped, vc, sizeof(vc));
    std::memcpy(static_cast<uint8_t*>(mapped) + dc, constants, sizeof(constants));
    std::memcpy(static_cast<uint8_t*>(mapped) + vb, points, sizeof(points));
    // Poison unused registers and non-position constants for the second draw.
    auto* alternate = static_cast<uint8_t*>(mapped) + sparse;
    std::memset(alternate, 0x3f, vb);
    std::memcpy(alternate + 58*16, vc + 58, 2*16);
    std::memcpy(alternate + 104*16, vc + 104, 4*16);
    std::memcpy(alternate + dc, constants[0], 16);
    upload->Unmap(0, nullptr);
    const auto address = upload->GetGPUVirtualAddress();
    D3D12_VERTEX_BUFFER_VIEW view{address + vb, sizeof(points), sizeof(points[0])};
    D3D12_VIEWPORT vp{0, 0, float(side), float(side), 0, 1};
    D3D12_RECT rect{0, 0, side, side};
    list->SetGraphicsRootSignature(backend.root_.Get());
    list->IASetVertexBuffers(0, 1, &view);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->RSSetViewports(1, &vp);
    list->RSSetScissorRects(1, &rect);
    D3D12_RESOURCE_BARRIER transition{};
    transition.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    transition.Transition = {depth.Get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
        D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_COPY_SOURCE};
    for (unsigned pass = 0; pass < 2; ++pass) {
        list->SetGraphicsRootConstantBufferView(0, address + pass*sparse);
        list->SetGraphicsRootConstantBufferView(1, address + pass*sparse + dc);
        list->SetPipelineState(pipelines[pass]);
        list->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
        list->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1, 0x5a, 0, nullptr);
        list->DrawInstanced(12, 1, 0, 0);
        list->ResourceBarrier(1, &transition);
        for (UINT plane = 0; plane < 2; ++plane) {
            D3D12_TEXTURE_COPY_LOCATION src{}, dst{};
            src.pResource = depth.Get();
            src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            src.SubresourceIndex = plane;
            dst.pResource = read[pass].Get();
            dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            dst.PlacedFootprint = fp[plane];
            list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        }
        if (!pass) {
            auto back = transition;
            back.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
            back.Transition.StateAfter = D3D12_RESOURCE_STATE_DEPTH_WRITE;
            list->ResourceBarrier(1, &back);
        }
    }
    CHECK(SUCCEEDED(list->Close()));
    ID3D12CommandList* work[] = {list.Get()};
    queue->ExecuteCommandLists(1, work);
    ComPtr<ID3D12Fence> fence;
    CHECK(SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))));
    HANDLE done = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    CHECK(done && SUCCEEDED(queue->Signal(fence.Get(), 1)));
    CHECK(SUCCEEDED(fence->SetEventOnCompletion(1, done)));
    CHECK(WaitForSingleObject(done, 30000) == WAIT_OBJECT_0 && fence->GetCompletedValue() == 1);
    CloseHandle(done);
    uint32_t packed[2][side * side]{};
    for (unsigned pass = 0; pass < 2; ++pass) {
        CHECK(SUCCEEDED(read[pass]->Map(0, nullptr, &mapped)));
        const auto* data = static_cast<const uint8_t*>(mapped);
        for (UINT y = 0; y < side; ++y) {
            auto* z = data + fp[0].Offset + y * fp[0].Footprint.RowPitch;
            auto* s = data + fp[1].Offset + y * fp[1].Footprint.RowPitch;
            for (UINT x = 0; x < side; ++x) {
                uint32_t depthBits;
                std::memcpy(&depthBits, z + 4*x, 4);
                const uint8_t stencil = rowBytes[1] == side ? s[x] : s[4*x+3];
                CHECK(stencil == 0x5a);
                packed[pass][y*side+x] = (depthBits & 0xffffffu) | (uint32_t(stencil) << 24);
            }
        }
        read[pass]->Unmap(0, &empty);
    }
    CHECK(!std::memcmp(packed[0], packed[1], sizeof(packed[0])));
    CHECK(packed[0][0] == 0x5affffffu);
    CHECK(packed[0][20*side+20] < packed[0][10*side+10] && packed[0][10*side+10] < packed[0][0]);
    std::printf("PASS shadow, exact D24S8 for %u pixels including overlapping triangles\n", side*side);
}
