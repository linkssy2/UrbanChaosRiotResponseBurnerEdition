#include "input.h"
#include "keys.h"
#include "profile.h"
#include "xbe_graphics_settings.h"
#include "xbe_online_guide_input.h"
#include <SDL3/SDL.h>
#include <array>
#include <atomic>
#include <cmath>
#include <shared_mutex>

namespace {
using WORD = uint16_t;
using BYTE = uint8_t;
using SHORT = int16_t;
using BOOL = bool;
constexpr bool TRUE = true;
constexpr int WHEEL_DELTA = 120;

SDL_Window* game_window;
SDL_WindowID game_id;
SDL_EventFilter previous_filter;
void* previous_filter_data;
std::atomic<bool> has_focus{};
std::array<std::atomic<bool>, 256> keys{};
float mouse_x, mouse_y;
int client_width, client_height;
bool focused() { return has_focus.load(); }

struct Key {
    SDL_Scancode scan;
    unsigned id;
};
constexpr Key special[] = {
    {SDL_SCANCODE_RETURN,VK_RETURN}, {SDL_SCANCODE_KP_ENTER,VK_RETURN},
    {SDL_SCANCODE_ESCAPE,VK_ESCAPE}, {SDL_SCANCODE_BACKSPACE,VK_BACK},
    {SDL_SCANCODE_TAB,VK_TAB}, {SDL_SCANCODE_SPACE,VK_SPACE},
    {SDL_SCANCODE_UP,VK_UP}, {SDL_SCANCODE_DOWN,VK_DOWN},
    {SDL_SCANCODE_LEFT,VK_LEFT}, {SDL_SCANCODE_RIGHT,VK_RIGHT},
    {SDL_SCANCODE_LSHIFT,VK_LSHIFT}, {SDL_SCANCODE_RSHIFT,VK_RSHIFT},
    {SDL_SCANCODE_LCTRL,VK_LCONTROL}, {SDL_SCANCODE_RCTRL,VK_RCONTROL},
    {SDL_SCANCODE_LALT,VK_LMENU}, {SDL_SCANCODE_RALT,VK_RMENU},
    {SDL_SCANCODE_HOME,VK_HOME}, {SDL_SCANCODE_END,VK_END},
    {SDL_SCANCODE_PAGEUP,VK_PRIOR}, {SDL_SCANCODE_PAGEDOWN,VK_NEXT},
    {SDL_SCANCODE_INSERT,VK_INSERT}, {SDL_SCANCODE_DELETE,VK_DELETE},
    {SDL_SCANCODE_PAUSE,19}, {SDL_SCANCODE_CAPSLOCK,20},
    {SDL_SCANCODE_NUMLOCKCLEAR,144}, {SDL_SCANCODE_SCROLLLOCK,145},
    {SDL_SCANCODE_KP_0,96}, {SDL_SCANCODE_KP_MULTIPLY,106},
    {SDL_SCANCODE_KP_PLUS,107}, {SDL_SCANCODE_KP_MINUS,109},
    {SDL_SCANCODE_KP_PERIOD,110}, {SDL_SCANCODE_KP_DIVIDE,111},
    {SDL_SCANCODE_SEMICOLON,186}, {SDL_SCANCODE_EQUALS,187},
    {SDL_SCANCODE_COMMA,188}, {SDL_SCANCODE_MINUS,189},
    {SDL_SCANCODE_PERIOD,190}, {SDL_SCANCODE_SLASH,191},
    {SDL_SCANCODE_GRAVE,192}, {SDL_SCANCODE_LEFTBRACKET,219},
    {SDL_SCANCODE_BACKSLASH,220}, {SDL_SCANCODE_RIGHTBRACKET,221},
    {SDL_SCANCODE_APOSTROPHE,222}, {SDL_SCANCODE_NONUSBACKSLASH,226}
};

constexpr unsigned key_id(SDL_Scancode s) {
    if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z) return 'A' + s - SDL_SCANCODE_A;
    if (s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_9) return '1' + s - SDL_SCANCODE_1;
    if (s == SDL_SCANCODE_0) return '0';
    if (s >= SDL_SCANCODE_KP_1 && s <= SDL_SCANCODE_KP_9) return 97 + s - SDL_SCANCODE_KP_1;
    if (s >= SDL_SCANCODE_F1 && s <= SDL_SCANCODE_F12) return VK_F1 + int(s) - SDL_SCANCODE_F1;
    for (const auto& k : special) if (k.scan == s) return k.id;
    return 0;
}

const char* key_name(unsigned id) {
    switch (id) {
    case VK_SHIFT: return "Shift";
    case VK_CONTROL: return "Ctrl";
    case VK_MENU: return "Alt";
    case VK_RETURN: return "Enter";
    }
    for (int i = 1; i < SDL_SCANCODE_COUNT; ++i)
        if (key_id(SDL_Scancode(i)) == id) return SDL_GetScancodeName(SDL_Scancode(i));
    return "Unknown";
}

bool pointer_position(float x, float y, float* out_x, float* out_y) {
    if (client_width <= 0 || client_height <= 0) return false;
    auto bounds = trial_graphics::ViewBounds(float(client_width),float(client_height),true);
    if (bounds.width <= 0 || bounds.height <= 0) return false;
    *out_x = (x - bounds.x) * 640.f / bounds.width;
    *out_y = (y - bounds.y) * 480.f / bounds.height;
    return true;
}
}

int TrialKeyMask(unsigned key) {
    if (key >= keys.size() || !focused()) return 0;
    if (key == VK_SHIFT) return (keys[VK_LSHIFT] || keys[VK_RSHIFT]) ? 0x8000 : 0;
    if (key == VK_CONTROL) return (keys[VK_LCONTROL] || keys[VK_RCONTROL]) ? 0x8000 : 0;
    if (key == VK_MENU) return (keys[VK_LMENU] || keys[VK_RMENU]) ? 0x8000 : 0;
    return keys[key] ? 0x8000 : 0;
}

#include "native_controls.inc"

namespace {
void reset_focus(bool active) {
    if (!active) TrialOnlineGuideHotkey(0x8, 0, 0); // WM_KILLFOCUS
    if (has_focus.exchange(active) == active) return;
    for (auto& key : keys) key.store(false);
    std::fill_n(release_keys, 256, false);
    for (auto& capture : controls_capture) capture.Cancel();
    intro_gate.Keyboard(0, false);
    intro_gate.FocusLost();
    title_gate.Context(false);
    menu_right_down = menu_right_pending = menu_right_consumed = escape_pause_held = false;
    captured = false;
    TrialGraphicsInputChanged();
}

void source_event(unsigned key, bool down, bool repeat) {
    if (!key || key >= keys.size() || !focused() || repeat) return;
    // ImGui still receives Guide navigation. Only retire an existing held
    // control here, so closing a blade cannot trigger a guest action.
    if (down && (TrialOnlineGuideOpen() || trial_coop::PauseBlocksKeyboard())) return;
    keys[key].store(down);
    if (!down) release_keys[key] = false;
    if (!down && key == VK_LBUTTON) xbox_KeyboardConsumeMouseClick(0);
    if (TrialOnlineGuideOpen() || trial_coop::PauseBlocksKeyboard()) return;
    auto& capture = controls_capture[0];
    if (capture.active && !capture.device) {
        if (key == VK_ESCAPE && down) capture.Cancel();
        else if (down) capture.Press(key);
        else if (!capture.armed) capture.Sample(RawKeyboardSource(key), KeyboardCapturePad(), true);
    }
    if (down) {
        title_gate.Press(true, false);
        xbox_KeyboardNoteInput();
    }
    if (key == VK_RETURN || key == VK_LBUTTON)
        intro_gate.Key(key == VK_RETURN ? 1 : 2, down, true);
    if (key == VK_LBUTTON && intro_gate.owner) {
        click_pending = false;
        xbox_KeyboardConsumeMouseClick(down);
        return;
    }
    if (key == VK_RBUTTON) TrialMenuRightButton(down);
    if (key == VK_LBUTTON && down && menu_mode && !TrialGraphicsOpen() && !release_keys[key]) {
        click_pending = pointer_position(mouse_x, mouse_y, &click_x, &click_y)
            && click_x >= 0 && click_x < 640 && click_y >= 0 && click_y < 480;
        xbox_KeyboardConsumeMouseClick(1);
    }
    xbox_KeyboardSourceEvent(key, down);
    if (!keyboard_is_mouse(key))
        menu_key_taps.Event(key, down, false, !intro_gate.owner && !TrialGraphicsOpen() && !release_keys[key]);
}

// Preserve the Guide's shared client-coordinate contract. Outside points
// must miss the toast, including a drag that ends outside the game window.
bool guide_click(const SDL_MouseButtonEvent& button) {
    if (button.button != SDL_BUTTON_LEFT || !focused()) return false;
    auto coord = [](float value) -> uint32_t {
        return value >= 0 && value < 32768 ? uint32_t(value) : 0xffffu;
    };
    return TrialOnlineGuideHotkey(button.down ? 0x201 : 0x202, 0,
                                  coord(button.x) | (coord(button.y) << 16));
}

// A filter retains quick press/release pairs and, unlike an SDL event watch,
// can stop Guide hotkeys and toast clicks before ImGui sees the same input.
// Never drain SDL events, pump SDL or touch the window here.
bool SDLCALL watch(void*, SDL_Event* event) {
    if (previous_filter && !previous_filter(previous_filter_data, event)) return false;
    const auto& e = *event;
    if (e.type < SDL_EVENT_WINDOW_FIRST || e.type > SDL_EVENT_MOUSE_WHEEL) return true;
    std::lock_guard lock(input_lock);
    const bool blocked = trial_coop::PauseBlocksKeyboard() && !TrialOnlineGuideOpen();
    switch (e.type) {
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        if (e.window.windowID == game_id) reset_focus(e.type == SDL_EVENT_WINDOW_FOCUS_GAINED);
        break;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
        if (e.key.windowID != game_id || !focused()) break;
        const auto key = key_id(e.key.scancode);
        if ((key == VK_F10 || key == VK_ESCAPE) &&
            TrialOnlineGuideHotkey(e.key.down ? 0x100 : 0x101, key, e.key.repeat ? 1 << 30 : 0))
            return false;
        if (!(key == VK_RETURN && (e.key.mod & SDL_KMOD_ALT) && e.key.down))
            source_event(key, e.key.down, e.key.repeat);
        if (blocked && !(e.key.mod & SDL_KMOD_ALT)) return false;
        break;
    }
    case SDL_EVENT_TEXT_INPUT:
        if (blocked && e.text.windowID == game_id) return false;
        break;
    case SDL_EVENT_TEXT_EDITING:
        if (blocked && e.edit.windowID == game_id) return false;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        constexpr unsigned buttons[] = {0, VK_LBUTTON, VK_MBUTTON, VK_RBUTTON, VK_XBUTTON1, VK_XBUTTON2};
        if (e.button.windowID != game_id || e.button.button >= std::size(buttons)) break;
        mouse_x = e.button.x;
        mouse_y = e.button.y;
        if (guide_click(e.button)) return false;
        source_event(buttons[e.button.button], e.button.down, false);
        if (blocked) return false;
        break;
    }
    case SDL_EVENT_MOUSE_WHEEL: {
        if (e.wheel.windowID != game_id || !focused() || TrialOnlineGuideOpen()) break;
        if (blocked) return false;
        float lines = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y;
        if (std::isfinite(lines) && lines) {
            xbox_KeyboardNoteInput();
            controls_capture[0].Wheel(lines > 0 ? 256 : 257);
            xbox_KeyboardWheel(int(std::lround(std::clamp(lines, -16.f, 16.f) * WHEEL_DELTA)));
        }
        break;
    }
    case SDL_EVENT_MOUSE_MOTION: {
        if (e.motion.windowID != game_id || !focused() || TrialOnlineGuideOpen()) break;
        if (blocked) return false;
        mouse_x = e.motion.x;
        mouse_y = e.motion.y;
        float x = e.motion.xrel, y = e.motion.yrel;
        if (!std::isfinite(x) || !std::isfinite(y) || (!x && !y)) break;
        xbox_KeyboardNoteInput();
        if (captured && roll_call::playing) {
            roll_call::mouse_x.fetch_add(std::lround(std::clamp(x, -1000000.f, 1000000.f)));
            roll_call::mouse_y.fetch_add(std::lround(std::clamp(y, -1000000.f, 1000000.f)));
            break;
        }
        if (!captured || KeyboardPort() < 0 || (KeyboardPort() == 1 && TrialCoopPresentation() == 2)) break;
        auto add = [](long& value, float delta) {
            value = std::lround(std::clamp(float(value) + delta, -1000000.f, 1000000.f));
        };
        if (trial_weapon_wheel::MouseDelta(x, y)) dx = dy = spin_dx = spin_dy = 0;
        else if (order_held) { add(order_x, x); add(order_y, y); }
        else { add(dx,x); add(dy,y); add(spin_dx,x); add(spin_dy,y); }
        break;
    }
    }
    return true;
}
}

void TrialInputWindow(void* window) {
    game_window = static_cast<SDL_Window*>(window);
    if (!game_window) return;
    game_id = SDL_GetWindowID(game_window);
    SDL_GetWindowSize(game_window, &client_width, &client_height);
    has_focus = (SDL_GetWindowFlags(game_window) & SDL_WINDOW_INPUT_FOCUS) != 0;
    const Profile profile;
    mouse_sensitivity = std::clamp(profile.read(L"Graphics", L"MouseSensitivity", 400), 1u, 1600u);
    mouse_invert = profile.read(L"Graphics", L"InvertMouseLook", 0, 1);
    SDL_EventFilter current{};
    void* data{};
    if (!SDL_GetEventFilter(&current, &data) || current != watch) {
        previous_filter = current;
        previous_filter_data = data;
        SDL_SetEventFilter(watch, nullptr);
    }
}

// Runs under the renderer's UI lock after SDL has fed the next frame. The
// title owns pad navigation except inside the Guide. Prevent an old click,
// held key or hover crossing a split-screen pause ownership transition.
void TrialInputUi() {
    auto& io = ImGui::GetIO();
    static int previous_owner = -1;
    const int owner = trial_coop::PauseOwner();
    const bool guide = TrialOnlineGuideOpen();
    if (guide) io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    else io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
    const bool blocked = !guide && (trial_coop::PauseBlocksKeyboard() ||
        (owner < 0 && (menu_mode || TrialGraphicsOpen()) && !TrialCoopMenuOpen() && !xbox_KeyboardMode()));
    if (blocked) io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
    else io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
    if (owner != previous_owner) {
        previous_owner = owner;
        io.ClearEventsQueue();
        io.ClearInputKeys();
        io.ClearInputMouse();
    }
}

void TrialInputMouse(float x, float y, bool, bool) {
    if (!game_window) return;
    int width = 0, height = 0;
    SDL_GetWindowSize(game_window, &width, &height);
    bool relative;
    {
        std::lock_guard lock(input_lock);
        client_width = width;
        client_height = height;
        mouse_x = x;
        mouse_y = y;
        relative = focused() && ((gameplay && !menu_mode && !TrialGraphicsOpen())
                                 || (roll_call::playing && !TrialOnlineGuideOpen()));
        if (captured != relative) {
            captured = relative;
            dx = dy = spin_dx = spin_dy = 0;
        }
    }
    if (SDL_GetWindowRelativeMouseMode(game_window) != relative)
        SDL_SetWindowRelativeMouseMode(game_window, relative);
}

// Keep native pointer targets, guest input boundaries and PC camera rotation
// in the same translation unit as the other title-specific guest callbacks.
#include "xbe_trial_guest_input.cpp"
