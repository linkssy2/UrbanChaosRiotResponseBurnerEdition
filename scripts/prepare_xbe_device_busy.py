"""Keep the original device-busy query nonblocking on the threaded renderer."""
from pathlib import Path
from prepare_xbe_perf import once

POLL = '''    // 96940 saves three registers, clears, then asks only whether to kick.
    const uint32_t caller = TrialGuestReadable(ctx.esp, 20) && R32(ctx.esp) == 0x969B8u
        ? R32(ctx.esp + 16) : 0;
    return g_backend && g_backend->DeviceBusy(caller == 0xA21F7u || caller == 0x9EA7Eu) ? 1u : 0u;'''

METHOD = '''    bool DeviceBusy(bool after_clear = false) override {
        // A clear still on the producer is necessarily pending at the poll.
        // Submit it in order without claiming GPU completion for later polls.
        if (after_clear && !unfenced_report_ && !cur_->cmds.empty() && cur_->cmds.back().op == Op::Clear) {
            Submit();
            return true;
        }
        // Queue one completion marker for new work; repeated polls must not extend it.
        if (!cur_->cmds.empty() || cur_->id - 1 > busy_probe_) {
            cur_->cmds.push_back(Cmd{Op::Flush});
            busy_probe_ = Submit();
            unfenced_report_ = false;
        }
        return done_.load(std::memory_order_acquire) < busy_probe_;
    }
'''

def render_thread(text):
    text = once(text, '    void SetGamma(const uint8_t* ramp) override {',
                METHOD+'\n    void SetGamma(const uint8_t* ramp) override {')
    text = once(text, '    Batch* cur_ = nullptr;',
                '    Batch* cur_ = nullptr;\n    uint64_t busy_probe_ = 0;\n    bool unfenced_report_ = false;')
    text = once(text, '        Cmd c{Op::GetReport};', '        unfenced_report_ = true;\n        Cmd c{Op::GetReport};')
    wait = '        Wait(Submit(), WaitFor::Flush, "flush");'
    return once(text, wait, wait + '\n        unfenced_report_ = false;')


def fixture(text):
    def method(name):
        start = text.index('    void ' + name + '(')
        return text[start:text.index('\n    }', start) + 6]
    witness = METHOD + method('GetReport') + '\n' + method('Flush')
    test = Path(__file__).with_name('test_xbe_device_busy.cpp').read_text()
    return once(once(test, '/* METHOD */', witness.replace(' override', '')), '/* POLL */', POLL)


def prepare(sdk, area):
    sdk, area = Path(sdk), Path(area)
    header = (sdk/'runtime/gpu/backend.h').read_text()
    header = once(header, '    virtual void Flush() = 0;',
        '    virtual void Flush() = 0;\n'
        '    virtual bool DeviceBusy(bool = false) { Flush(); return false; }')
    (area/'src/gpu').mkdir(exist_ok=True)
    (area/'src/gpu/backend.h').write_text(header)
    path = area/'src/compat/render_thread.cpp'
    text = render_thread(path.read_text())
    path.write_text(text)
    (area/'src/compat/test_device_busy.cpp').write_text(fixture(text))
    path = area/'src/compat/d3d8.cpp'
    text = path.read_text()
    text = once(text, '''    // shortcut: synchronous busy query; replace with nonblocking completion polling after boot parity.
    if (g_backend) g_backend->Flush();
    return 0;''', POLL)
    path.write_text(text)
