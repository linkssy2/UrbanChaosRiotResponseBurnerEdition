#pragma once
#include "xbe_shader_cache.h"
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <deque>
#include <thread>
#include <vector>

namespace uc_xbe_shader_cache {
// Init owns the device, root signature and shader blobs through Finish. Only the
// caller builds descriptors and publishes PSOs. Workers never touch renderer maps.
class PipelineWarmBatch {
    struct Job {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc;
        D3D12_INPUT_ELEMENT_DESC elements[16];
        std::vector<uint64_t> keys;
        Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline;
    };
    std::deque<Job> jobs_;
    ID3D12Device* device_ = nullptr;
    std::atomic<size_t> next_{0};
    std::array<std::jthread, 4> workers_; // destroy first if Init unwinds

    static bool SameShader(D3D12_SHADER_BYTECODE a, D3D12_SHADER_BYTECODE b) {
        return a.BytecodeLength == b.BytecodeLength &&
               (a.pShaderBytecode == b.pShaderBytecode || !a.BytecodeLength ||
                !std::memcmp(a.pShaderBytecode, b.pShaderBytecode, a.BytecodeLength));
    }

    void Build() {
        for (;;) {
            const size_t i = next_.fetch_add(1, std::memory_order_relaxed);
            if (i >= jobs_.size()) return;
            auto& job = jobs_[i];
            auto desc = job.desc;
            desc.InputLayout.pInputElementDescs = job.elements;
            if (FAILED(CreatePipeline(device_, desc, job.pipeline.GetAddressOf())))
                job.pipeline.Reset(); // leave misses to the normal synchronous draw path
        }
    }

public:
    void Add(uint64_t key, D3D12_GRAPHICS_PIPELINE_STATE_DESC desc) {
        // Different Xbox states can reduce to identical D3D12 state. Compare the
        // complete state. Separate source keys can compile to identical bytecode.
        const auto layout = desc.InputLayout;
        if (layout.NumElements > 16) return;
        desc.InputLayout.pInputElementDescs = nullptr;
        const size_t bytes = layout.NumElements * sizeof(D3D12_INPUT_ELEMENT_DESC);
        auto comparable = desc;
        for (auto& job : jobs_) {
            comparable.VS.pShaderBytecode = job.desc.VS.pShaderBytecode;
            comparable.PS.pShaderBytecode = job.desc.PS.pShaderBytecode;
            if (!std::memcmp(&job.desc, &comparable, sizeof(desc)) &&
                (!bytes || !std::memcmp(job.elements, layout.pInputElementDescs, bytes)) &&
                SameShader(job.desc.VS, desc.VS) && SameShader(job.desc.PS, desc.PS)) {
                job.keys.push_back(key);
                return;
            }
        }
        auto& job = jobs_.emplace_back();
        job.desc = desc;
        if (bytes) std::memcpy(job.elements, layout.pInputElementDescs, bytes);
        job.keys.push_back(key);
    }

    size_t Size() const { return jobs_.size(); }

    void Start(ID3D12Device* device) {
        device_ = device;
        const unsigned cores = std::thread::hardware_concurrency();
        const size_t lanes = std::min({jobs_.size(), workers_.size(), size_t(cores ? cores - 1 : 0)});
        for (size_t i = 0; i < lanes; ++i) {
            try { workers_[i] = std::jthread([this] { Build(); }); }
            catch (...) { break; } // Finish also works with no workers
        }
    }

    void Finish(auto& pipelines) {
        Build();
        for (auto& worker : workers_) if (worker.joinable()) worker.join();
        for (const auto& job : jobs_) if (job.pipeline)
            for (uint64_t key : job.keys) pipelines.try_emplace(key, job.pipeline);
    }
};
}
