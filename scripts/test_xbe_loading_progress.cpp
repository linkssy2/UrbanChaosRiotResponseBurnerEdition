#undef NDEBUG
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>
#include "cpu/x86_ops.h"

constexpr uint32_t loader = 0x4E8364, stack = 0x28000, clockStamp = loader + 20;
constexpr uint32_t archive = 0x8E061, transition = 0x5C389;
struct Run {
    alignas(16) uint8_t memory[0x520000];
    unsigned services, icons, presents;
    float alpha;
    uint32_t image;
};
static Run reference, candidate;
static Run* run;
static float now;
static float presentDelay;
struct TestClock : std::chrono::steady_clock {
    static time_point now() {
        return time_point{std::chrono::duration_cast<duration>(std::chrono::duration<float>(::now))};
    }
};
static bool interrupt;

// Use the generated update and icon/fade bodies. Mock the clock, application
// service and renderer at their guest call boundaries.
X86_FUNC(sub_001F4F10) { x87_push(ctx, now); ctx.esp += 4; }
X86_FUNC(sub_0005AAB0) { ctx.eax = 0x12000; ctx.esp += 4; }
X86_FUNC(sub_0005BAE0) { ++run->services; ctx.esp += 4; }
X86_FUNC(sub_002D6780) { ctx.eax = uint32_t(X87_ST(0)); x87_pop(ctx); ctx.esp += 4; }
X86_FUNC(sub_00065760) {
    run->alpha = X86_MEMF32(loader + 16);
    run->image = X86_MEM32(ctx.esp + 4);
    ++run->icons;
    if (interrupt) throw 1;
    ctx.esp += 4;
}
X86_FUNC(sub_00087100) { ctx.eax = ctx.ecx; ctx.esp += 20; }
X86_FUNC(sub_00054960) { ctx.esp += 12; }
X86_FUNC(sub_000656D0) { std::abort(); }
X86_FUNC(sub_00017060) { std::abort(); }
X86_FUNC(sub_00017160) { std::abort(); }
X86_FUNC(sub_00017E40) { std::abort(); }
X86_FUNC(sub_00018CE0) { std::abort(); }
void x86_resume(X86Context&, uint8_t*, const X86Resume&) { std::abort(); }
void x86_icall(X86Context& ctx, uint8_t* base, uint32_t target) {
    assert(target >= 1 && target <= 3);
    assert(X86_MEM32(ctx.esp) == (target == 1 ? 0x6508Cu : target == 2 ? 0x6509Cu : 0x650A7u));
    if (target == 3) { ++run->presents; now += presentDelay; }
    ctx.esp += target == 3 ? 4 : 8;
}
/* sub_00064BF0 */
/* Before */
/* After */

static void Seed(Run& r, float time = 0.f) {
    std::memset(&r, 0, sizeof(r));
    auto* base = r.memory;
    X86_MEM32(0x5150B0) = 0x15000;
    X86_MEM32(0x15000) = 0x16000;
    for (unsigned i = 0; i < 3; ++i) X86_MEM32(0x16020 + i * 4) = i + 1;
    for (unsigned i = 0; i < 4; ++i) X86_MEM32(0x515450 + i * 4) = 0x17000 + i;
    const uint32_t cases[] = {0x64C4A, 0x64C7E, 0x64C90, 0x64CBC, 0x64D10, 0x64CC6};
    std::memcpy(base + 0x64DA0, cases, sizeof(cases));
    X86_MEMF32(0x44BF94) = 1.f;
    X86_MEMF32(0x4523C8) = 2.f;
    X86_MEMF32(0x4505CC) = 255.f;
    X86_MEMF32(0x44C5FC) = .2f;
    X86_MEMF32(0x44FE58) = .04f;
    X86_MEMF32(clockStamp) = time;
    X86_MEMF32(loader + 24) = time;
}

static void Call(Run& r, float time, uint32_t caller = archive, uint32_t flags = 0, uint32_t obj = loader) {
    auto* base = r.memory;
    run = &r;
    now = time;
    X86Context c{};
    c.ecx = obj;
    c.esp = stack;
    c.fs_base = 0x19000;
    c.ebx = 111; c.edi = 222; c.ebp = 333; c.esi = 444;
    X86_MEM32(c.fs_base) = 0x1234;
    X86_MEM32(stack) = caller;
    for (unsigned i = 0; i < 3; ++i) X86_MEM32(stack + 4 + i * 4) = (flags >> i) & 1;
    (&r == &reference ? Before : After)(c, base);
    assert(c.esp == stack + 16 && X86_MEM32(c.fs_base) == 0x1234);
    assert(c.ebx == 111 && c.edi == 222 && c.ebp == 333 && c.esi == 444);
}

static void SameState() {
    assert(reference.services == candidate.services);
    assert(!std::memcmp(reference.memory + loader, candidate.memory + loader, 32));
    assert(!std::memcmp(reference.memory + 0x515460, candidate.memory + 0x515460, 8));
}

int main() {
    Seed(reference);
    Seed(candidate);
    auto* base = candidate.memory;
    const uint32_t callers[] = {archive, 0x8DAF8, 0x895DD, 0x946CD};
    // At 1 ms resolution the 120 Hz cap permits one preview every 9 ms.
    // Start with an expired icon timer to catch any early animation advance.
    unsigned previous = 0;
    for (unsigned i = 0; i <= 1000; ++i) {
        const float time = float(i) / 1000.f;
        const auto full = reference.presents, shown = candidate.presents;
        const auto image = X86_MEM32(0x515464);
        Call(reference, time, callers[i % 4]);
        Call(candidate, time, callers[i % 4]);
        SameState();
        const bool due = full != reference.presents;
        assert(candidate.presents == shown + (due || i - previous >= 9));
        if (candidate.presents != shown) {
            previous = i;
            const float expected = time < .5f ? time * 2.f : 1.f;
            assert(std::fabs(candidate.alpha - expected) < .00001f);
            assert(candidate.image == (due ? reference.image : 0x17000 + image));
        }
    }
    assert(reference.presents >= 4 && reference.services >= 20);
    assert(candidate.icons == candidate.presents && candidate.presents > 100);

    // Each rejected request must leave the stock timing and rendering intact.
    for (unsigned test = 0; test < 16; ++test) {
        Seed(candidate, 2.f);
        uint32_t caller = archive, obj = loader, flags = 0;
        float time = 2.1f;
        switch (test) {
        case 0: caller = 0x5AD37; break;
        case 1: obj = loader + 0x100; X86_MEMF32(obj + 20) = 2.f; break;
        case 2: X86_MEM32(loader + 28) = 1; break;
        case 3: X86_MEM32(loader + 28) = 0xFFFFFFFF; break;
        case 4: X86_MEMF32(0x44C5FC) = .3f; break;
        case 5: X86_MEM32(0x5150B0) = 0; break;
        case 6: flags = 1; break;
        case 7: flags = 2; break; // forced, no present
        case 8: flags = 4; break;
        case 9: time = 1.99f; break;
        case 10: time = std::numeric_limits<float>::quiet_NaN(); break;
        case 11: X86_MEM32(loader + 8) = 2; break;
        case 12: X86_MEM32(loader + 8) = 3; break;
        case 13: X86_MEM32(loader + 8) = 4; break;
        case 14: X86_MEMF32(loader + 16) = 1.5f; break;
        case 15: caller = transition; X86_MEM32(loader + 8) = 2; X86_MEMF32(loader + 16) = .1f; break;
        }
        reference = candidate;
        Call(reference, time, caller, flags, obj);
        Call(candidate, time, caller, flags, obj);
        SameState();
        assert(candidate.presents == reference.presents && candidate.icons == reference.icons);
    }
    Call(reference, 2.25f, transition);
    Call(candidate, 2.25f, transition);
    SameState();
    assert(X86_MEM32(loader + 8) == 3 && candidate.presents == 1);

    Seed(candidate, 3.f);
    X86_MEM32(loader + 8) = 2;
    Call(candidate, 3.f, transition);
    assert(X86_MEM32(loader + 8) == 2);
    Call(candidate, 3.001f, transition);
    assert(X86_MEM32(loader + 8) == 3 && candidate.presents == 1 && candidate.icons == 0);

    Seed(candidate, 4.f);
    X86_MEMF32(loader + 16) = .99f;
    reference = candidate;
    interrupt = true;
    try { Call(candidate, 4.01f); std::abort(); } catch (int) {}
    SameState();
    interrupt = false;
    // A frame limiter or VSync can hold each present longer than 1/120 s.
    // Model the 59,300 archive callbacks seen during one loading card.
    // Also cover presents that use up the entire 200 ms update period.
    float start = 0.f;
    for (unsigned cap : {30u, 60u, 90u, 5u, 4u, 1u}) {
        presentDelay = 1.f / cap;
        start += 30.f;
        Seed(candidate, start);
        Call(candidate, start + .21f); // original 200 ms update
        assert(candidate.presents == 1);
        double time = now;
        for (unsigned i = 0; i < 59300; ++i) {
            const unsigned previous = candidate.presents;
            Call(candidate, float(time), callers[i % 4]);
            if (!i) assert(candidate.presents == previous);
            time += .000001 + (previous != candidate.presents ? presentDelay : 0.f);
        }
        assert(candidate.presents > 1 && candidate.presents <= 10);
        assert(time < start + (cap >= 30u ? .65f : .31f + 10.f * presentDelay));
        std::printf("%u Hz: 59300 callbacks, %u presents\n", cap, candidate.presents);
    }

    // After a single slow full draw, still service input immediately, resume
    // the pending full update at 120 Hz and leave the preview clock alone.
    Seed(candidate, 200.f);
    presentDelay = .25f;
    Call(candidate, 200.21f);
    const auto serviced = candidate.services;
    const float returned = now;
    presentDelay = 0.f;
    Call(candidate, returned);
    assert(candidate.services == serviced + 1 && candidate.presents == 1);
    Call(candidate, returned + .008f);
    assert(candidate.presents == 1 && X86_MEMF32(clockStamp) == 200.21f);
    Call(candidate, returned + .009f);
    assert(candidate.presents == 2 && X86_MEMF32(clockStamp) == returned + .009f);
    Call(candidate, returned + .019f);
    assert(candidate.presents == 3 && X86_MEMF32(clockStamp) == returned + .009f);

    // Non-archive calls, flags, transitions and a replaced stamp must still
    // take the guest path even immediately after a slow presentation.
    for (unsigned test = 0; test < 7; ++test) {
        const float t = 210.f + test;
        Seed(candidate, t);
        presentDelay = .25f;
        Call(candidate, t + .21f);
        presentDelay = 0.f;
        uint32_t caller = archive, flags = 0;
        switch (test) {
        case 0: caller = 0x5AD37; break;
        case 1: caller = transition; break;
        case 2: flags = 1; break;
        case 3: flags = 2; break;
        case 4: flags = 4; break;
        case 5: X86_MEM32(loader + 8) = 2; break;
        case 6: X86_MEMF32(clockStamp) = t; break;
        }
        reference = candidate;
        Call(reference, now, caller, flags);
        Call(candidate, now, caller, flags);
        SameState();
        assert(candidate.presents == reference.presents && candidate.icons == reference.icons);
    }
    std::puts("Loading progress timing, fade, icon phase and fallback checks passed");
}
