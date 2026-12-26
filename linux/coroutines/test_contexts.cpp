// Extra glibc context-switch coverage. Both threads use identical guest addresses.
#include "cpu/x86_ops.h"
#include <cfenv>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

X86_EXTERN_FUNC(sub_001FB790);
X86_EXTERN_FUNC(sub_001FB930);
X86_EXTERN_FUNC(sub_001FBA40);

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #expr); std::abort(); } } while (0)
constexpr uint32_t wrapper = 0x1000, va = 0x2000, object = 0x3000, table = 0x4000, count = 1000;

X86_FUNC(__imp__sub_001FBA40) {
    CHECK(X86_MEM32(ctx.ecx) == va);
    ctx.esp += 4;
}

void x86_icall(X86Context& ctx, uint8_t* base, uint32_t target) {
    CHECK(target == 0x1234 && ctx.eax == object && ctx.ecx == object && ctx.edx == table);
    CHECK(X86_MEM32(ctx.esp) == 0x1FB826 && X86_MEM8(va + 0x2D));
    CHECK(std::fesetround(FE_UPWARD) == 0);
    const auto marker = ~ctx.thread_handle;
    ctx.xmm[2].u[3] = X86_MEM32(ctx.fs_base) = marker;
    ctx.st[2] = 2.75;
    for (unsigned i = 0; i < count; ++i) {
        ctx.ecx = wrapper;
        X86_PUSH32(0x76543210);
        sub_001FB930(ctx, base);
        CHECK(ctx.eax == 1 && ctx.xmm[2].u[3] == marker && ctx.st[2] == 2.75);
        CHECK(X86_MEM32(ctx.fs_base) == marker && std::fegetround() == FE_UPWARD);
    }
    ctx.esp += 4;
}

static void exercise(uint32_t id) {
    std::vector<uint8_t> memory(0x800000);
    auto* base = memory.data();
    X86Context ctx{};
    ctx.thread_handle = id;
    ctx.esp = 0x700000;
    ctx.fs_base = 0x8000;
    ctx.xmm[2].u[3] = X86_MEM32(ctx.fs_base) = id;
    ctx.st[2] = 1.25;
    X86_MEM32(0x51C3DC) = 0x600000;
    X86_MEM32(wrapper) = va;
    X86_MEM32(va + 0x28) = object;
    X86_MEM8(va + 0x2C) = 1;
    X86_MEM32(object) = table;
    X86_MEM32(table + 0x5C) = 0x1234;
    CHECK(std::fesetround(FE_DOWNWARD) == 0);
    for (unsigned i = 0; i <= count; ++i) {
        ctx.ecx = va;
        X86_PUSH32(0x11111111);
        sub_001FB790(ctx, base);
        CHECK(ctx.eax == (i == count) && ctx.esp == 0x700000 && !X86_MEM8(va + 0x2D));
        CHECK(ctx.xmm[2].u[3] == id && ctx.st[2] == 1.25 && X86_MEM32(ctx.fs_base) == id);
        CHECK(std::fegetround() == FE_DOWNWARD);
    }
    ctx.ecx = wrapper;
    X86_PUSH32(0x11111111);
    sub_001FBA40(ctx, base);
    CHECK(ctx.esp == 0x700000);
}

int main() {
    std::thread a(exercise, 1), b(exercise, 2);
    a.join();
    b.join();
}
