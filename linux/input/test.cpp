// Exercise the real SDL event filter and host/SDK polling paths without guest assets.
#include "input.h"
#include "keys.h"
#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "imgui.h"
#include "xbe_controls.h"
#include "xbe_coop.h"
#include "xbe_coop_pause.h"
#include "xbe_host_input.h"
#include "xbe_health_packs.h"
#include "xbe_intro_skip.h"
#include "xbe_online_guide_input.h"
#include "xbe_weapon_wheel.h"
#include <SDL3/SDL.h>
#include <cassert>
#include <fstream>
#include <iostream>

void TrialMenuKeysBegin();
void TrialMenuKeysEnd();
void TrialGameplay();
void TrialInputPublish();
void TrialMouseTake(long*, long*, unsigned*);
int ucrr_host_menu_pointer(float*,float*,int*);

namespace {
std::filesystem::path work;
SDL_WindowID window_id;
bool reloading;

void focus(bool active) {
    SDL_Event e{};
    e.type = active ? SDL_EVENT_WINDOW_FOCUS_GAINED : SDL_EVENT_WINDOW_FOCUS_LOST;
    e.window.windowID = window_id;
    assert(SDL_PushEvent(&e));
}
void key(SDL_Scancode scan, bool down, bool repeat = false, bool consumed = false) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    e.key.windowID = window_id;
    e.key.scancode = scan;
    e.key.down = down;
    e.key.repeat = repeat;
    assert(SDL_PushEvent(&e) == !consumed);
}
void click(unsigned button, bool down, bool consumed = false) {
    SDL_Event e{};
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.windowID = window_id;
    e.button.button = button;
    e.button.down = down;
    e.button.x = 640; e.button.y = 360;
    assert(SDL_PushEvent(&e) == !consumed);
}
void motion(float x, float y) {
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.windowID = window_id;
    e.motion.xrel = x; e.motion.yrel = y;
    assert(SDL_PushEvent(&e));
}
}

// Only replace services outside the input subsystem. No controller samples are mocked.
const app::GameInfo app::kGame = {.pad = TrialInputPad};
std::filesystem::path app::ExeDir() { return work; }
std::string app::Utf8(const std::filesystem::path& path) { return path.native(); }
void logx::Write(logx::Level, const char*, ...) {}
namespace trial_graphics { float AspectRatio() { return 16.f/9; } }
namespace trial_weapon_wheel {
void Cancel(unsigned) {}
bool Blocked(unsigned) { return false; }
bool MouseDelta(float,float) { return false; }
void Input(unsigned,bool,bool,bool,float,float,Kind) {}
void PublishInput(unsigned) {}
}
void TrialHealthPackInput(unsigned,bool,bool) {}
void TrialHealthPackRequest(unsigned,TrialHealthPackUse) {}
TrialHealthPackStatus TrialHealthPackSnapshot(unsigned) { return {}; }
void TrialAimInput(unsigned,bool,bool) {}
void TrialRagdollDragInput(unsigned,bool) {}
void TrialConversationPublish(bool,bool) {}
void TrialReloadPublish(bool down,bool enabled) { reloading = down && enabled; }
unsigned TrialCoopPresentation() { return 0; }
bool TrialGraphicsOpen() { return TrialOnlineGuideOpen(); }
bool TrialCoopMenuOpen() { return false; }
void TrialFrontendObjectivesInput(bool) {}
void TrialCoopMenuPad(bool,uint32_t,uint8_t,uint8_t,int16_t,int16_t,unsigned) {}

int main() {
    char pattern[] = "/tmp/uc-keys-XXXXXX";
    assert(mkdtemp(pattern));
    work = pattern;
    assert(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD));
    auto* window = SDL_CreateWindow("input-check",1280,720,0);
    assert(window);
    window_id = SDL_GetWindowID(window);
    auto file = work / "xboxrecomp.ini";
    std::ofstream(file) << "[Graphics]\r\nMouseSensitivity=523\r\nOther=élève\r\n[KeyboardMouse]\r\nBinding2_0=85\r\n";
    TrialInputWindow(window);
    focus(true);
    assert(xbox_KeyboardBinding(2,0) == 'U');
    auto controls = trial_controls::Snapshot();
    controls.invert_mouse = 1;
    controls.keyboard[3][0] = 'Z';
    std::string error;
    assert(trial_controls::Apply(controls,error));
    assert(xbox_KeyboardBinding(3,0) == 'Z');
    std::ifstream saved(file);
    std::string text((std::istreambuf_iterator<char>(saved)),{});
    assert(text.find("Other=élève") != text.npos && text.find("binding3_0=90") != text.npos);
    std::filesystem::remove(file);
    std::filesystem::remove(work);

    key(SDL_SCANCODE_DOWN,true);
    key(SDL_SCANCODE_DOWN,false);
    TrialMenuKeysBegin();
    assert(input::Poll(0).buttons & 2);
    assert(input::Poll(0).buttons & 2);
    assert(!input::Poll(1).connected);
    TrialMenuKeysEnd();
    TrialMenuKeysBegin();
    assert(!(input::Poll(0).buttons & 2));
    TrialMenuKeysEnd();
    key(SDL_SCANCODE_RETURN,true);
    assert(input::Poll(0).analog[0] == 255 && (input::Poll(0).buttons & 16));
    key(SDL_SCANCODE_RETURN,false);
    click(SDL_BUTTON_LEFT,true);
    click(SDL_BUTTON_LEFT,false);
    float x,y;
    int press;
    assert(ucrr_host_menu_pointer(&x,&y,&press) && x == 320 && y == 240 && press == 1);
    assert(ucrr_host_menu_pointer(&x,&y,&press) && !press);
    click(SDL_BUTTON_RIGHT,true);
    click(SDL_BUTTON_RIGHT,false);
    assert(input::Poll(0).analog[1] == 255);
    assert(!input::Poll(0).analog[1]);
    click(SDL_BUTTON_RIGHT,true);
    key(SDL_SCANCODE_F10,true,false,true);
    assert(TrialOnlineGuideOpen());
    key(SDL_SCANCODE_F10,true,true,true);
    key(SDL_SCANCODE_F10,false,false,true);
    assert(TrialOnlineGuideOpen() && !TrialKeyMask(VK_F10));
    click(SDL_BUTTON_RIGHT,false);
    key(SDL_SCANCODE_ESCAPE,true,false,true);
    assert(trial_online_guide_back.exchange(false));
    key(SDL_SCANCODE_ESCAPE,true,true,true);
    assert(!trial_online_guide_back && !TrialKeyMask(VK_ESCAPE));
    key(SDL_SCANCODE_ESCAPE,false);
    key(SDL_SCANCODE_RETURN,true);
    assert(!input::Poll(0).analog[0]);
    key(SDL_SCANCODE_F10,true,false,true);
    key(SDL_SCANCODE_F10,false,false,true);
    key(SDL_SCANCODE_RETURN,true,true);
    assert(!TrialOnlineGuideOpen() && !TrialKeyMask(VK_RETURN));
    key(SDL_SCANCODE_RETURN,false);
    assert(!input::Poll(0).analog[1] && !input::Poll(0).analog[0]);
    TrialOnlineToastBounds(true,620,340,640,380);
    click(SDL_BUTTON_LEFT,true);
    click(SDL_BUTTON_LEFT,false);
    assert(!TrialOnlineGuideOpen());
    TrialOnlineToastBounds(true,620,340,660,380);
    click(SDL_BUTTON_LEFT,true,true);
    assert(TrialOnlineGuideOpen() && trial_online_achievement_open.exchange(false));
    click(SDL_BUTTON_LEFT,false,true);
    TrialOnlineGuideSetOpen(false);
    assert(ucrr_host_menu_pointer(&x,&y,&press) && !press);
    click(SDL_BUTTON_LEFT,true,true);
    focus(false);
    assert(!trial_online_toast_pressed);
    TrialOnlineToastBounds(false);
    TrialOnlineGuideSetOpen(false);
    key(SDL_SCANCODE_F10,true);
    assert(!TrialOnlineGuideOpen());
    focus(true);
    assert(!input::Poll(0).analog[0]); // neutral poll rearms the movie skip gate
    TrialIntroMovie(1,1,true,true);
    click(SDL_BUTTON_LEFT,true);
    TrialIntroAdvance(0.4f);
    assert(!TrialIntroTake(1,0));
    TrialIntroAdvance(0.3f);
    assert(TrialIntroTake(1,0));
    TrialIntroClose(1);
    assert(!input::Poll(0).analog[7]);
    click(SDL_BUTTON_LEFT,false);
    TrialGameplay();
    TrialInputMouse(640,360,false,false);
    key(SDL_SCANCODE_W,true);
    key(SDL_SCANCODE_A,true);
    click(SDL_BUTTON_LEFT,true);
    auto p = input::Poll(0);
    assert(p.lx < -23000 && p.ly > 23000 && p.ly < 23200 && p.analog[7] == 255);
    motion(10,-5);
    long dx,dy;
    unsigned sensitivity;
    TrialMouseTake(&dx,&dy,&sensitivity);
    assert(dx == 10 && dy == 5 && sensitivity == 523);
    TrialOnlineGuideSetOpen(true);
    motion(11,9);
    click(SDL_BUTTON_LEFT,false);
    click(SDL_BUTTON_LEFT,true);
    TrialOnlineGuideSetOpen(false);
    assert(!input::Poll(0).analog[7] && !input::Poll(0).ly);
    click(SDL_BUTTON_LEFT,false);
    TrialMouseTake(&dx,&dy,&sensitivity);
    assert(!dx && !dy);
    key(SDL_SCANCODE_R,true);
    TrialInputPublish();
    assert(reloading);
    focus(false);
    TrialInputPublish();
    assert(!reloading && !TrialKeyMask('W') && !input::Poll(0).analog[7]);
    focus(true);
    assert(!input::Poll(0).ly);

    int count = 0;
    SDL_free(SDL_GetGamepads(&count));
    if (count) return 77; // Never take over physical devices for a fixture.
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    auto id0 = SDL_AttachVirtualJoystick(&desc);
    auto id1 = SDL_AttachVirtualJoystick(&desc);
    auto* first = SDL_OpenJoystick(id0);
    auto* second = SDL_OpenJoystick(id1);
    assert(first && second);
    input::Init(true);
    assert(SDL_SetJoystickVirtualAxis(first,SDL_GAMEPAD_AXIS_LEFTX,-18900));
    assert(SDL_SetJoystickVirtualAxis(second,SDL_GAMEPAD_AXIS_RIGHTY,14500));
    assert(SDL_SetJoystickVirtualButton(first,SDL_GAMEPAD_BUTTON_EAST,true));
    assert(SDL_SetJoystickVirtualButton(second,SDL_GAMEPAD_BUTTON_WEST,true));
    SDL_UpdateGamepads();
    trial_coop::layout = trial_coop::Layout{1,0};
    trial_coop::SetActive(true);
    auto a = input::Poll(0), b = input::Poll(1);
    assert(a.connected && a.ry == -14501 && !a.lx && !a.analog[1] && a.analog[2]);
    assert(b.connected && b.lx == -18900 && b.analog[1] && !b.analog[2]);
    TrialOnlineGuideSetOpen(true);
    assert(!input::Poll(0).ry && !input::Poll(1).analog[1]);
    TrialOnlineGuideSetOpen(false);
    assert(!input::Poll(0).analog[2] && !input::Poll(1).analog[1]);
    focus(false);
    assert(input::Poll(0).connected && !input::Poll(0).ry && !input::Poll(1).analog[1]);
    focus(true);
    assert(!input::Poll(0).analog[2] && !input::Poll(1).analog[1]);
    trial_coop::layout = trial_coop::Layout{0,-1};
    key(SDL_SCANCODE_W,true);
    assert(input::Poll(1).ly == 32767 && input::Poll(0).ly <= 0);
    key(SDL_SCANCODE_W,false);
    ImGui::CreateContext();
    trial_coop::pause_state.owner = 0;
    TrialInputUi();
    assert(ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_NoMouse);
    click(SDL_BUTTON_LEFT,true,true);
    key(SDL_SCANCODE_W,true,false,true);
    assert(!TrialKeyMask('W') && !TrialKeyMask(VK_LBUTTON));
    click(SDL_BUTTON_LEFT,false,true);
    key(SDL_SCANCODE_W,false,false,true);
    key(SDL_SCANCODE_F10,true,false,true);
    key(SDL_SCANCODE_F10,false,false,true);
    TrialInputUi();
    assert(!(ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_NoMouse));
    assert(ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_NavEnableGamepad);
    TrialOnlineGuideSetOpen(false);
    trial_coop::pause_state.owner = 1;
    TrialInputUi();
    assert(!(ImGui::GetIO().ConfigFlags & (ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NavEnableGamepad)));
    key(SDL_SCANCODE_W,true);
    assert(TrialKeyMask('W'));
    key(SDL_SCANCODE_W,false);
    trial_coop::ResetPauseOwner();
    ImGui::DestroyContext();
    assert(SDL_DetachVirtualJoystick(id0));
    input::OnDeviceEvent(SDL_EVENT_GAMEPAD_REMOVED,id0);
    assert(!input::Poll(0).connected && input::Poll(1).connected);
    SDL_CloseJoystick(first);
    SDL_CloseJoystick(second);
    SDL_DetachVirtualJoystick(id1);
    SDL_DestroyWindow(window);
    SDL_Quit();
    std::cout << "Native input checks passed\n";
}
