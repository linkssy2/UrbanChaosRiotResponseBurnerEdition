// Linux counterpart of scripts/xbe_trial_coroutines.cpp. The guest's callbacks
// share one 64 KiB Xbox stack but each needs its own resumable native call tree.
#include "cpu/x86_ops.h"
#include <cstdio>
#include <cstdlib>
#include <list>
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>

namespace {
constexpr uint32_t guest_size = 0x10000;
constexpr size_t host_size = 64u << 20;  // Match kernel/threads.cpp, demand paged.

[[noreturn]] void fail(uint32_t address, const char* reason) {
    std::fprintf(stderr, "[UCRR-COROUTINE] %08X: %s\n", address, reason);
    std::abort();
}

struct Snapshot {
    X86Context regs;
    uint32_t exception_list;

    void save(const X86Context& ctx, uint8_t* base) {
        regs = ctx;
        exception_list = X86_MEM32(ctx.fs_base);
    }

    void load(X86Context& ctx, uint8_t* base) const {
        ctx = regs;
        X86_MEM32(ctx.fs_base) = exception_list;
    }
};

void run_callback();

struct Coroutine {
    uint32_t address, stack_base;
    uint32_t stack_offset = guest_size;
    uint8_t stack_copy[guest_size];
    Snapshot state;
    X86Context& cpu;
    uint8_t* memory;
    ucontext_t native{}, *parent = nullptr;
    bool finished = false;
    void* mapping;
    size_t mapping_size;

    Coroutine(uint32_t va, X86Context& ctx, uint8_t* base)
        : address(va), stack_base(X86_MEM32(0x51C3DC)), cpu(ctx), memory(base) {
        if (!stack_base || stack_base > UINT32_MAX - guest_size)
            fail(address, "invalid Xbox stack");
        state.save(ctx, base);
        state.regs.eax = state.regs.ebx = state.regs.ecx = address;
        state.regs.esp = stack_base + 0xFFF4;

        const long guard = sysconf(_SC_PAGESIZE);
        if (guard <= 0) fail(address, "cannot determine page size");
        mapping_size = host_size + guard;
        mapping = mmap(nullptr, mapping_size, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK, -1, 0);
        if (mapping == MAP_FAILED || mprotect(mapping, guard, PROT_NONE) != 0)
            fail(address, "cannot allocate guarded native stack");
        if (getcontext(&native) != 0) fail(address, "getcontext failed");
        native.uc_stack = {static_cast<uint8_t*>(mapping) + guard, 0, host_size};
        native.uc_link = nullptr;
        makecontext(&native, run_callback, 0);
    }

    ~Coroutine() { munmap(mapping, mapping_size); }
    Coroutine(const Coroutine&) = delete;
    Coroutine& operator=(const Coroutine&) = delete;

    void save() {
        state.save(cpu, memory);
        stack_offset = cpu.esp - stack_base;
        if (stack_offset > guest_size) fail(address, "stack outside guest context");
        std::memcpy(stack_copy + stack_offset, memory + stack_base + stack_offset, guest_size - stack_offset);
    }

    void load() const {
        std::memcpy(memory + stack_base + stack_offset, stack_copy + stack_offset, guest_size - stack_offset);
        state.load(cpu, memory);
    }
};

// List nodes have stable addresses, including ucontext's internal FPU pointers.
thread_local std::list<Coroutine> g_ucrr_coroutines;
thread_local Coroutine* active;

Coroutine* ucrr_coroutine_find(uint32_t va) {
    for (auto& c : g_ucrr_coroutines)
        if (c.address == va) return &c;
    return nullptr;
}

void ucrr_coroutine_destroy(uint32_t va) {
    for (auto it = g_ucrr_coroutines.begin(); it != g_ucrr_coroutines.end(); ++it) {
        if (it->address != va) continue;
        if (it->parent) fail(va, "destroying running callback");
        g_ucrr_coroutines.erase(it);
        return;
    }
}

void run_callback() {
    auto& c = *active;
    auto& ctx = c.cpu;
    auto* base = c.memory;
    const uint32_t object = X86_MEM32(c.address + 0x28);
    if (object) {
        const bool alternate = X86_MEM8(c.address + 0x2C) != 0;
        ctx.eax = ctx.ecx = object;
        ctx.edx = X86_MEM32(object);
        X86_PUSH32(alternate ? 0x001FB826u : 0x001FB83Du);
        x86_icall(ctx, base, X86_MEM32(ctx.edx + (alternate ? 0x5C : 0x58)));
    } else {
        std::fprintf(stderr, "[UCRR-COROUTINE] %08X: missing callback object\n", c.address);
    }
    c.finished = true;
    setcontext(c.parent);
    fail(c.address, "cannot return to parent");
}
}  // namespace

X86_FUNC(sub_001FB790) {
    const uint32_t va = ctx.ecx;
    auto* c = ucrr_coroutine_find(va);
    if (!c) c = &g_ucrr_coroutines.emplace_back(va, ctx, base);
    if (c->parent) fail(va, "recursive resume");
    if (&c->cpu != &ctx || c->memory != base) fail(va, "changed guest thread");
    if (!c->finished) {
        auto* caller = active;
        Snapshot root;
        if (caller) caller->save();
        else root.save(ctx, base);
        ucontext_t resume;
        c->parent = &resume;
        active = c;
        c->load();
        X86_MEM8(va + 0x2D) = 1;
        if (swapcontext(&resume, &c->native) != 0) fail(va, "cannot resume callback");
        c->save();
        c->parent = nullptr;
        active = caller;
        if (caller) caller->load();
        else root.load(ctx, base);
    }
    X86_MEM8(va + 0x2D) = 0;
    ctx.eax = c->finished ? 1 : 0;
    ctx.esp += 4;
}

X86_FUNC(sub_001FB930) {
    const uint32_t va = ctx.ecx ? X86_MEM32(ctx.ecx) : 0;
    ctx.eax = 1;
    ctx.esp += 4;  // Save the guest state after RET to avoid repeating the yield.
    if (!active || active->address != va) return;
    if (swapcontext(&active->native, active->parent) != 0) fail(va, "cannot yield");
}

X86_EXTERN_FUNC(__imp__sub_001FBA40);
X86_FUNC(sub_001FBA40) {
    if (ctx.ecx) ucrr_coroutine_destroy(X86_MEM32(ctx.ecx));
    __imp__sub_001FBA40(ctx, base);
}
