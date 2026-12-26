"""Share the title's pad mapper, bindings and guest polling gates with Linux."""
from pathlib import Path
import re
import sys


def adapt_sdl(sdk):
    """Use physical device indices for the SDK, logical player slots for the title."""
    code = (sdk / "core/input.cpp").read_text()
    # Only the SDK's optional launcher references these three public symbols.
    # Keep its ABI without a file-driven controller in the game. Our fixture
    # connects virtual hardware directly through SDL on its private instance.
    start = code.index("// XBE_TEST_PADS=N")
    code = code[:start] + code[code.index("void RemovePad(", start):]
    start = code.index("void StartTestPads()")
    code = code[:start] + """void StartTestPads() {}
void TickTestPads() {}
void StopTestPads() {}

""" + code[code.index("void OnDeviceEvent(", start):]
    changes = [
        ("    TickTestPadsLocked();\n", ""),
        ("    StartTestPadsLocked();\n", ""),
        ('#include "core/input.h"',
         '#include "core/input.h"\n#include "xbe_controller_device.h"\n#include "xbe_coop_input.h"'),
        ("g_pads[i] = nullptr;", """g_pads[i] = nullptr;
        if (i < 2) (i ? trial_controller::second_family : trial_controller::family).store(trial_controller::Xbox);"""),
        ("if (SDL_Gamepad* pad = port >= 0 && port < 4 ? g_pads[port] : nullptr) {",
         """const int physical = trial_coop::PhysicalPort(port, trial_coop::Active());
        if (SDL_Gamepad* pad = physical >= 0 ? g_pads[physical] : nullptr) {
            if (physical < 2) (physical ? trial_controller::second_family : trial_controller::family)
                .store(trial_controller::Identify(SDL_GetRealGamepadType(pad)));"""),
        ("if (port >= 0 && port < 4 && g_pads[port]) SDL_RumbleGamepad(g_pads[port], left, right, 0);",
         """const int physical = trial_coop::PhysicalPort(port, trial_coop::Active());
    if (physical >= 0 && g_pads[physical]) SDL_RumbleGamepad(g_pads[physical], left, right, 0);"""),
    ]
    for old, new in changes:
        if code.count(old) != 1:
            raise ValueError(f"Unexpected controller backend at {old}")
        code = code.replace(old, new)
    return code


def adapt(src):
    code = (src / "xbe_trial_menu_input.cpp").read_text()
    for unit in ("xbe_keyboard_bindings", "xbe_controls_backend", "xbe_controller_bindings"):
        code = code.replace(f'#include "{unit}.inc"', (src / (unit + ".inc")).read_text())

    def splice(start, end, replacement=""):
        nonlocal code
        a = code.index(start)
        b = code.index(end, a + len(start))
        code = code[:a] + replacement + code[b:]

    # The SDL event loop owns the window, pointer and focus. Keep physical key
    # IDs in the existing xboxrecomp.ini format so both directions migrate.
    splice("#define NOMINMAX", "#include <algorithm>")
    code = code.replace('#include "native/runtime/menu_cursor.h"', '')
    code = code.replace("HWND game_window;", "")
    splice("constexpr UINT kCapture", "struct XBOX_GAMEPAD")
    splice("bool focused(){", "BOOL keyboard_key_down")
    splice("int controller_path(", "}\n#define xbox_KeyboardMode")
    splice("namespace trial_input_profile {", "struct UCRRKeyboardConfig")
    splice("    unsigned scan=MapVirtualKeyA", "    return label;",
           '    std::snprintf(label,sizeof(label),"%s",key_name(source));\n')
    splice("void ControlsCaptureMessage(", "}\nnamespace trial_controls {")
    splice("static HCURSOR TrialMenuCursor()", "void TrialGraphicsInputChanged()")
    splice("void TrialCoopPauseImGuiInput()", "int TrialMouseActive()")
    splice("    RECT r;POINT p;", "    if(click_pending)",
           "    if(!pointer_position(mouse_x, mouse_y, x, y))return 0;\n")
    splice("void TrialPointerMessage(", "void TrialInputPad(")
    code = code.replace("PostMessage(game_window,kCapture,0,0);", "")
    code = code.replace("GetTickCount64()", "SDL_GetTicks()").replace("GetAsyncKeyState(", "TrialKeyMask(")
    code = code.replace("void TrialGraphicsInputChanged(){\n    std::lock_guard guard(input_lock);", """void TrialGraphicsInputChanged(){
    std::lock_guard guard(input_lock);
    if (TrialOnlineGuideOpen()) {
        menu_right_down = menu_right_pending = menu_right_consumed = escape_pause_held = false;
        intro_gate.FocusLost();
        title_gate.Context(false);
        roll_call::mouse_x = roll_call::mouse_y = 0;
    }""")
    code = code.replace("last_pad[port]=pad;", """last_pad[port]=pad;
    if (game_window && (!focused() || TrialOnlineGuideOpen())) {
        release_pad[port]=pad;
        pad={}; pad.connected=controller_connected || keyboard_port;
        return;
    }""")

    # Keep the same profile defaults, validation and serializers. Replace the
    # Windows profile cache and temporary file with a native transaction.
    splice("    wchar_t path[MAX_PATH],dir[MAX_PATH]", "    wchar_t section[2048]",
           "    Profile temp; bool ok=true;\n")
    splice("    if(ok)WritePrivateProfileStringW(nullptr", "bool Apply(const Draft&",
           "    return ok && temp.commit();\n}\n")
    code = code.replace('L"%s', 'L"%ls')
    code = code.replace("WritePrivateProfileStringW(", "set_value(")
    code = code.replace("WritePrivateProfileSectionW(", "set_section(")
    code = code.replace('wchar_t value[2];missing[kind]=GetPrivateProfileStringW(section,key,L"",value,2,path)==0;',
                        'missing[kind]=!path.has(section,key);')
    code = code.replace("wchar_t path[MAX_PATH],key[32];", "wchar_t path[MAX_PATH];wchar_t key[32];")
    code = code.replace("wchar_t path[MAX_PATH];", "const Profile path;")
    code = code.replace("if(!controller_path(path))return;", "").replace("if(controller_path(path))", "")
    code = code.replace("GetPrivateProfileIntW(", "read_value(")
    code = code.replace("trial_input_profile::Read(path,", "path.read(")

    # Use C++ synchronization on Linux. Identical publication and read sites.
    code = re.sub(r"static BOOL CALLBACK (\w+_load)\(PINIT_ONCE,PVOID,PVOID\*\)", r"static bool \1()", code)
    code = re.sub(r"InitOnceExecuteOnce\(&(\w+),(\w+),nullptr,nullptr\)", r"std::call_once(\1,\2)", code)
    code = re.sub(r"static SRWLOCK (\w+)=SRWLOCK_INIT;", r"static std::shared_mutex \1;", code)
    code = re.sub(r"static INIT_ONCE (\w+)=INIT_ONCE_STATIC_INIT;", r"static std::once_flag \1;", code)
    code = re.sub(r"InterlockedCompareExchange\(&(\w+),0,0\)", r"\1.load()", code)
    code = re.sub(r"InterlockedExchange\(&(\w+),", r"\1.exchange(", code)
    code = code.replace("static LONG ", "static std::atomic<int> ")
    for action, method in (("Acquire", "lock"), ("Release", "unlock")):
        for mode, suffix in (("Exclusive", ""), ("Shared", "_shared")):
            code = re.sub(action + "SRWLock" + mode + r"\(&(\w+)\)", rf"\1.{method}{suffix}()", code)
    return code


if __name__ == "__main__":
    dest = Path(sys.argv[2]) / "native_controls.inc"
    contents = adapt(Path(sys.argv[1]))
    dest.parent.mkdir(parents=True, exist_ok=True)
    if not dest.exists() or dest.read_text() != contents:
        dest.write_text(contents)
