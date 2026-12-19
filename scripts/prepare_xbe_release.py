"""Stage default-off support logging and exclude heavy developer diagnostics."""
from pathlib import Path


def once(source, old, new):
    assert source.count(old) == 1, old
    return source.replace(old, new, 1)


def prepare_support_progress(area):
    """Apply after the ISO, render queue and D3D12 transforms on the shared runtime."""
    compat = Path(area) / 'src/compat'
    tag = '// UC_SUPPORT_PROGRESS'
    header = '#ifdef UC_BURNER_RELEASE\n#include "xbe_support_progress.h"\n#endif\n'
    (compat / 'xbe_support_progress.h').write_text(Path(__file__).with_name('xbe_support_progress.h').read_text())
    for name in ('files.cpp', 'render_thread.cpp', 'd3d8.cpp', 'd3d12.cpp'):
        path = compat / name
        code = path.read_text()
        if tag in code:
            assert code.startswith(tag + '\n' + header)
            continue
        if name == 'files.cpp':
            # Keep load milestones visible even after the ordinary file-open quota.
            anchor = '    LOG_FIRST(400, "open %s", name.c_str());'
            assert code.count(anchor) == 2
            code = code.replace(anchor, '''#ifdef UC_BURNER_RELEASE
    if (logx::SessionEnabled() && uc_progress::MapFile(name)) {
        LOGI("open %s", name.c_str());
    } else
#endif
''' + anchor)
        elif name == 'render_thread.cpp':
            anchor = '            done_cv_.wait(lock, [&] { return done_.load() >= id; });'
            code = once(code, anchor, '''#ifdef UC_BURNER_RELEASE
            if (logx::SessionEnabled()) {
                while (!done_cv_.wait_for(lock, std::chrono::seconds(5), [&] { return done_.load() >= id; })) {
                    lock.unlock();
                    uc_progress::Report(unsigned(kind), id, done_.load());
                    lock.lock();
                }
            } else
#endif
''' + anchor)
        elif name == 'd3d8.cpp':
            # A failed renderer cannot receive commands. Shut down before wrapping
            # the half-initialized object in the render thread (issue 43, Proton).
            code = '#include "kernel/kernel.h"\n' + code
            code = once(code, '        if (!g_backend->Init(w, h)) LOGE("d3d: renderer init failed");',
                        '''        if (!g_backend || !g_backend->Init(w, h)) {
            LOGE("d3d: renderer init failed");
            kernel::Shutdown(0x55434701);
        }''')
        else:
            for call, label in (
                ('CreateDXGIFactory2(0, IID_PPV_ARGS(&factory_))', 'DXGI factory'),
                ('dev_->CreateCommandQueue(&qd, IID_PPV_ARGS(&queue_))', 'command queue'),
                ('sc1.As(&swap_)', 'swap-chain interface'),
            ):
                anchor = '    ' + ('if (FAILED(' + call + ')) return false;' if label == 'DXGI factory' else call + ';')
                code = once(code, anchor, f'''    if (const HRESULT hr = {call}; FAILED(hr)) {{
        LOGE("d3d12: {label} failed (0x%08X)", unsigned(hr));
        return false;
    }}''')
            for anchor, stage in (
                ('    fence_->SetEventOnCompletion(value, event_);\n    WaitForSingleObject(event_, INFINITE);', 'value'),
                ('    HRESULT presented = swap_->Present(vsync ? 1 : 0, !vsync && tearing_ ? DXGI_PRESENT_ALLOW_TEARING : 0);', 'UINT64_MAX'),
            ):
                code = once(code, anchor, '#ifdef UC_BURNER_RELEASE\n    uc_progress::Mark(' + stage +
                            ');\n#endif\n' + anchor + '\n#ifdef UC_BURNER_RELEASE\n    uc_progress::Mark(0);\n#endif')
        path.write_text(tag + '\n' + header + code)


def quiet_environment_probes(area):
    """Exclude optional diagnostic work, including its environment lookups."""
    area = Path(area)
    begin = '#ifndef UC_BURNER_RELEASE // UC_RELEASE_ENVIRONMENT\n'
    end = '#endif // UC_RELEASE_ENVIRONMENT\n'
    probes = (
        ('src/common/xbe_trial_coroutines.cpp', 'CoroutineTrace',
         '    if(getenv("UCRR_COROUTINE_TRACE"))fprintf(stderr,\n'
         '            "[UCRR-COROUTINE] Created context=%08X guest_stack=%08X\\n",\n'
         '            context_va, coroutine->guest_stack_base);\n'),
        ('src/compat/d3d12.cpp', 'DeviceDebugLayer',
         '    if (GetEnvironmentVariableW(L"XBE_D3D12_DEBUG", nullptr, 0)) {\n'
         '        ComPtr<ID3D12Debug> dbg;\n'
         '        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&dbg)))) dbg->EnableDebugLayer();\n'
         '    }\n'),
    )
    fixture = ['// Actual guarded production blocks; diagnostic dependencies are intentionally undeclared.\n'
               '// A missing release guard must fail compilation, not silently stub the work.\n'
               '#pragma once\n#ifndef UC_BURNER_RELEASE\n#error Release policy is required\n#endif\n']
    for relative, name, block in probes:
        path = area / relative
        source = path.read_text()
        original = source.replace(begin, '').replace(end, '')
        guarded = begin + block + end
        updated = once(original, block, guarded)
        assert updated.replace(begin, '').replace(end, '') == original
        # Removing the diagnostic block cannot change any functional statement.
        assert updated.replace(guarded, '') == original.replace(block, '')
        path.write_text(updated)
        fixture.append('inline void TestRelease' + name + '() {\n' + guarded + '}\n')
    (area / 'src/compat/test_release_environment.h').write_text(''.join(fixture))


def prepare(sdk, area):
    sdk, area = Path(sdk), Path(area)
    core = area / 'src/core'
    core.mkdir(exist_ok=True)
    original = (sdk / 'runtime/core/log.h').read_text()
    start = original.index('#define LOGD(')
    quiet = '''// Default-off support logging; developer captures remain compiled out.
#ifdef UC_BURNER_RELEASE
namespace logx { bool SessionEnabled(); void SessionFrame(double fps); }
#define LOGD(...) ((void)0)
#define LOGI(...) do { if (::logx::SessionEnabled()) ::logx::Write(::logx::Level::Info, __VA_ARGS__); } while (0)
#define LOGW(...) do { if (::logx::SessionEnabled()) ::logx::Write(::logx::Level::Warn, __VA_ARGS__); } while (0)
#define LOGR(...) do { if (::logx::SessionEnabled()) ::logx::Write(::logx::Level::Report, __VA_ARGS__); } while (0)
#define LOG_FIRST(n, ...) do { if (::logx::SessionEnabled()) { static std::atomic<int> _c{0}; if (_c.fetch_add(1, std::memory_order_relaxed) < (n)) LOGI(__VA_ARGS__); } } while (0)
#define LOGE(...) ::logx::Write(::logx::Level::Error, __VA_ARGS__)
#else
'''
    (core / 'log.h').write_text(original[:start] + quiet + original[start:] + '\n#endif\n')
    diag = (sdk / 'runtime/core/diag.h').read_text()
    quiet_diag = '''#pragma once
#include <filesystem>
#ifdef UC_BURNER_RELEASE
namespace diag {
inline constexpr bool Perf() { return false; }
inline const std::filesystem::path& CaptureDir() {
    static const std::filesystem::path empty;
    return empty;
}
}
#else
'''
    (core / 'diag.h').write_text(quiet_diag + diag + '\n#endif\n')

    log = (sdk / 'runtime/core/log.cpp').read_text()
    # Errors still reach the bounded failure report; support logs require opt-in.
    release_log = '#ifdef UC_BURNER_RELEASE\n' + Path(__file__).with_name('xbe_release_log.cpp').read_text() + '\n#else\n'
    (area / 'src/compat/log.cpp').write_text(release_log + log + '\n#endif\n')

    render = (sdk / 'runtime/gpu/render_thread.cpp').read_text()
    # These clocks measure diagnostic spans only; waits and frame pacing remain.
    assert render.count('auto t = Clock::now();') == 5
    render = render.replace('auto t = Clock::now();',
                            'auto t = diag::Perf() ? Clock::now() : Clock::time_point{};')
    render = once(render, 'uint64_t Ns(Clock::time_point t) { return ',
                  'uint64_t Ns(Clock::time_point t) { if (!diag::Perf()) return 0; return ')
    for line in ('g_perf_capture_ns += Ns(t);',
                 '(late ? g_perf_sync_late : g_perf_sync_block)++;',
                 'g_perf_wait_ns += ns;', 'g_perf_wait_kind_ns[size_t(kind)] += ns;',
                 'g_perf_waits++;'):
        assert line in render
        render = render.replace(line, 'if (diag::Perf()) ' + line)
    (area / 'src/compat/render_thread.cpp').write_text(render)

    main_path = area / 'src/compat/main.cpp'
    main = main_path.read_text()
    main = once(main, '    auto dir = ExeDir() / "CrashDumps";',
                '#ifdef UC_BURNER_RELEASE\n    logx::Flush();\n    return EXCEPTION_CONTINUE_SEARCH;\n#else\n'
                '    auto dir = ExeDir() / "CrashDumps";')
    main = once(main, '    return EXCEPTION_CONTINUE_SEARCH;\n}\n\nvoid DumpThreads()',
                '    return EXCEPTION_CONTINUE_SEARCH;\n#endif\n}\n\nvoid DumpThreads()')
    main = once(main, '            if (wp == VK_F3) DumpThreads();',
                '#ifndef UC_BURNER_RELEASE\n            if (wp == VK_F3) DumpThreads();\n#endif')
    main = once(main, '    if (relaunched && !logx::kVerbose) LOGR("Relaunched: %s", IMAGE_XBE);\n    else app::LogSystem();',
                '#ifdef UC_BURNER_RELEASE\n    if (logx::SessionEnabled()) app::LogSystem();\n#else\n    if (relaunched && !logx::kVerbose) LOGR("Relaunched: %s", IMAGE_XBE);\n    else app::LogSystem();\n#endif')
    main = main.replace('The game failed to start, see the log in the logs folder.',
                        'The game failed to start. Run Burner Edition Setup to verify your imported game files.')
    main_path.write_text(main)

    # No allocator observation wrappers in release: retain original weak bodies.
    probe = area / 'src/common/xbe_heap_probe.cpp'
    probe.write_text('#ifndef UC_BURNER_RELEASE\n' + probe.read_text() + '\n#endif\n')
    header = area / 'src/compat/xbe_audio_loop.h'
    audio = header.read_text()
    audio = once(audio, 'bool Active();', '#ifdef UC_BURNER_RELEASE\ninline constexpr bool Active(){return false;}\ninline constexpr bool SnapshotDue(){return false;}\ninline uint64_t ClockMicros(){return 0;}\ninline void Append(Record){}\ninline void OutputState(uint32_t,uint64_t,uint32_t){}\n#else\nbool Active();')
    audio = once(audio, 'void OutputState(uint32_t queued, uint64_t render_us, uint32_t result);',
                 'void OutputState(uint32_t queued, uint64_t render_us, uint32_t result);\n#endif')
    audio = once(audio, 'bool TrialAudioTraceStart(const char* output_csv);',
                 '#ifdef UC_BURNER_RELEASE\ninline bool TrialAudioTraceStart(const char*){return false;}\n#else\nbool TrialAudioTraceStart(const char* output_csv);\n#endif')
    audio = once(audio, '    return message==0x100',
                 '#ifdef UC_BURNER_RELEASE\n    return false;\n#else\n    return message==0x100')
    audio = once(audio, '        !(lparam&((uint64_t(1)<<29)|(uint64_t(1)<<30)));',
                 '        !(lparam&((uint64_t(1)<<29)|(uint64_t(1)<<30)));\n#endif')
    header.write_text(audio)
    implementation = area / 'src/compat/xbe_audio_loop.cpp'
    implementation.write_text('#ifndef UC_BURNER_RELEASE\n' + implementation.read_text() + '\n#endif\n')

    fixture = Path(__file__).with_name('test_xbe_release.cpp').read_text()
    (area / 'src/compat/test_release.cpp').write_text(fixture)
    from prepare_xbe_release_gpu import prepare as prepare_gpu
    prepare_gpu(area)
    gpu = area / 'src/compat/d3d12.cpp'
    gpu.write_text(once(gpu.read_text(), '        fps_ = fps_n_ / el;\n',
        '        fps_ = fps_n_ / el;\n#ifdef UC_BURNER_RELEASE\n        logx::SessionFrame(fps_);\n#endif\n'))
    quiet_environment_probes(area)
