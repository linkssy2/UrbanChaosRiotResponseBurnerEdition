// Compare with the complete register file for every slot each real VS reads.
#undef NDEBUG
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include "gpu/state.h"

using gpu::State;
using D3D12_GPU_VIRTUAL_ADDRESS = uint64_t;
/* HASH */
static uint64_t Shader(const char* src) {
    return Hash(src, std::strlen(src), Hash("main", 4, Hash("vs_5_0", 6)));
}
static const uint64_t a = Shader(R"vs(/* VS0 */)vs");
static const uint64_t b = Shader(R"vs(/* VS1 */)vs");

struct Mock {
    static constexpr size_t bytes = sizeof(State::vsc);
    struct Alloc { uint8_t* cpu; uint64_t gpu; };
    struct { uint64_t vsc = 0; } binds_;
    Mock* cl_ = this;
    bool ext_ = false;
    decltype(State::vsc) last_vsc_{};
    uint64_t last_vsc_gpu_ = 0, last_dc_gpu_ = 0;
    const State* last_vsc_state_ = nullptr;
    uint64_t last_vsc_revision_ = 0;
    /* FIELDS */
    std::array<std::array<uint8_t, bytes>, 12> blocks{};
    uint64_t next = 0, bound = 0;
    bool timing = false;
    Alloc Upload(size_t n, unsigned align) {
        assert(n == bytes && align == 256);
        auto& block = blocks[next % blocks.size()];
        if (!timing) block.fill(0x9E);
        return {block.data(), ++next * bytes};
    }
    void SetGraphicsRootConstantBufferView(unsigned i, uint64_t address) {
        assert(i == 0 && address && address % 256 == 0);
        bound = address;
    }
    /* RESET */
    __declspec(noinline) void Draw(const State& s, uint64_t hash, uint64_t vsc_revision = 0) {
        struct { uint64_t vh; } sh{hash};
        if (ext_) InvalidateDrawState(true);
        /* UPLOAD */
        /* BIND */
        /* RECORD */
        if (timing) return;
        assert(bound == binds_.vsc && bound == vsc_gpu);
        const auto& data = blocks[bound / bytes - 1];
        const bool sparse = !ext_ && (hash == a || hash == b);
        const auto* full = reinterpret_cast<const uint8_t*>(s.vsc.data());
        for (size_t i = 0; i < bytes; ++i) {
            const auto r = i / 16;
            bool read = (58 <= r && r <= 59) || (104 <= r && r <= 107);
            assert(data[i] == (!sparse || read ? full[i] : 0x9E));
        }
        if (ext_) {
            assert(vc.cpu == data.data());
            std::memset(vc.cpu, 0xDD, bytes);
            last_vsc_gpu_ = 0;  // DrawEnd
            binds_ = {};
        }
    }
};

static volatile uint64_t sink;
static double Bench(uint64_t hash) {
    Mock q;
    q.timing = true;
    State s;
    const auto start = std::chrono::steady_clock::now();
    for (unsigned i = 1; i <= 100000; ++i) {
        s.vsc[104][0] = float(i);
        q.Draw(s, hash, i);
    }
    sink = q.next;
    return std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / 100000;
}

int main(int argc, char** argv) {
    assert(a == 0xf506f535956e266aULL && b == 0x344a3c805dd951f3ULL);
    State s;
    std::memset(s.vsc.data(), 0x37, sizeof(s.vsc));
    for (size_t i = 0; i < sizeof(s.vsc); ++i) {
        Mock q;
        q.Draw(s, a, 1);
        q.Draw(s, b, 1);
        assert(q.next == 1);
        q.Draw(s, a ^ 1, 1);
        assert(q.next == 2);
        reinterpret_cast<uint8_t*>(s.vsc.data())[i] ^= 0x80;
        q.Draw(s, b, 2);
        const unsigned reg = unsigned(i / 16);
        const bool selected = (reg == 58 || reg == 59 || (reg >= 104 && reg <= 107));
        assert(q.next == (selected ? 3 : 2));
        q.Draw(s, b ^ 1, 2);
        assert(q.next == (selected ? 4 : 3));
        q.Draw(s, a);
        const auto before = q.next;
        q.InvalidateDrawState(false);
        q.bound = 0;
        q.Draw(s, b);
        assert(q.next == before);
        q.InvalidateDrawState(true);
        q.Draw(s, b);
        assert(q.next == before + 1);
        q.ext_ = true;
        q.Draw(s, a);
        q.ext_ = false;
        q.Draw(s, b);
        q.Draw(s, 0);
        assert(q.next == before + 4);
    }
    std::printf("PASS two real VS hashes, 3072 byte changes, sparse/full transitions, resets, extensions\n");
    if (argc > 1 && !std::strcmp(argv[1], "--bench")) {
        std::array<double, 9> full{}, partial{};
        for (unsigned i = 0; i < full.size(); ++i) {
            if (i % 2) { full[i] = Bench(0); partial[i] = Bench(a); }
            else { partial[i] = Bench(a); full[i] = Bench(0); }
        }
        std::sort(full.begin(), full.end());
        std::sort(partial.begin(), partial.end());
        std::printf("Changing c104, CPU mock upload median ns/draw full=%.2f sparse=%.2f\n", full[4], partial[4]);
    }
}
