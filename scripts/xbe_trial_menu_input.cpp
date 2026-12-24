#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include "app/app.h"
#include "core/input.h"
#include "imgui.h"
#include "xbe_roll_call.h"
#include "xbe_trial_graphics_ui.h"
#include "xbe_intro_skip.h"
#include "xbe_audio_loop.h"
#include "xbe_conversation_skip.h"
#include "xbe_controls.h"
#include "xbe_player_actions.h"
#include "xbe_controls_capture.h"
#include "xbe_coop.h"
#include "xbe_coop_pause.h"
#include "xbe_coop_cinematics.h"
#include "xbe_health_packs.h"
#include "xbe_health_settings.h"
#include "xbe_aim_mode.h"
#include "xbe_ragdoll_drag.h"
#include "xbe_menu_key_taps.h"
#include "xbe_graphics_settings.h"
#include "xbe_weapon_wheel.h"

namespace {
std::recursive_mutex input_lock;
HWND game_window;
std::atomic<bool> menu_mode{true};
bool gameplay=false, captured=false, click_pending=false;
// The keyboard has one shared binding set. Its logical guest port follows
// character selection only during co-op, including an owned pause screen.
int KeyboardPort(){return trial_coop::Active()?trial_coop::KeyboardPlayer():0;}
int input_pause_owner=-1;
float click_x,click_y;
long dx=0,dy=0,order_x=0,order_y=0;
long spin_dx=0,spin_dy=0;
bool spin_button_held[2]={true,true};
TrialHealthPackGesture health_gesture[2];
bool partner_key_held=false;
int firearm_direction=0;
thread_local int firearm_sample_direction=0;
thread_local bool controller_reload_sample=false;
bool wheel_was_blocked[2]{},wheel_release_filter[2]{};
bool wheel_keyboard[2]{true,false};
bool wheel_input_held[2]{},wheel_wait_release[2]{};
trial_weapon_wheel::Kind wheel_kind[2]{};
float spin_x=0,spin_y=0;
uint64_t spin_tick=0;
unsigned order_phase=0,order_buttons=0,order_selection=0;
unsigned mouse_sensitivity=400;
unsigned mouse_invert=0;
bool order_held=false;
bool escape_pause_held=false;
bool menu_right_down=false,menu_right_pending=false,menu_right_consumed=false;
bool release_keys[256]={};
input::Pad last_pad[4]{},release_pad[4]{};
trial_intro::Gate intro_gate;
trial_intro::TitleGate title_gate;
trial_input::MenuKeyTaps menu_key_taps;
thread_local bool menu_key_update=false;
constexpr UINT kCapture=WM_APP+71;
constexpr UINT kPauseRelease=WM_APP+72;
struct XBOX_GAMEPAD { WORD wButtons=0; BYTE bAnalogButtons[8]={}; SHORT sThumbLX=0,sThumbLY=0,sThumbRX=0,sThumbRY=0; };
const WORD controller_digital[]={16,32,64,128,1,2,4,8};
bool focused(){return game_window&&GetForegroundWindow()==game_window;}
BOOL keyboard_key_down(int key){return !trial_coop::PauseBlocksKeyboard()&&focused()&&!release_keys[key]&&!(key==VK_RBUTTON&&menu_right_consumed)&&((GetAsyncKeyState(key)&0x8000)||(menu_key_update&&menu_key_taps.Retained(key)));}
int controller_path(wchar_t* path){auto p=app::ExeDir()/L"xboxrecomp.ini";if(p.native().size()>=MAX_PATH)return 0;wcscpy_s(path,MAX_PATH,p.c_str());return 1;}
}
#define xbox_KeyboardMode TrialGameplayKeyboardMode
#include "xbe_keyboard_bindings.inc"
#undef xbox_KeyboardMode
int xbox_KeyboardMode(){const int owner=trial_coop::PauseOwner();return owner<0?TrialGameplayKeyboardMode():trial_coop::Keyboard(unsigned(owner));}
#include "xbe_controls_backend.inc"

static bool WeaponWheelBlocks(unsigned slot){
    return slot<2&&(trial_weapon_wheel::Blocked(slot)||wheel_release_filter[slot]);
}
static void WeaponWheelReleaseGuard(unsigned slot){
    const bool keys=KeyboardPort()==int(slot);
    const auto profile=trial_controls::Snapshot(keys?0:slot);
    auto preserved=[&](unsigned source,bool keyboard){
        const auto* bindings=keyboard?profile.keyboard:profile.controller;
        for(unsigned action:{8u,9u,10u,16u,17u,18u,19u})
            for(unsigned assigned:bindings[action])if(assigned==source)return true;
        return false;
    };
    auto block=[&](unsigned source,bool keyboard){
        if(!source||preserved(source,keyboard))return;
        if(keyboard){if(source<256)release_keys[source]=(GetAsyncKeyState(source)&0x8000)!=0;}
        else if(source<=8)release_pad[slot].analog[source-1]=last_pad[slot].analog[source-1];
        else if(source<=16)release_pad[slot].buttons|=last_pad[slot].buttons&controller_digital[source-9];
        else if(source<=24){
            const short values[]={last_pad[slot].lx,last_pad[slot].ly,last_pad[slot].rx,last_pad[slot].ry};
            short* held[]={&release_pad[slot].lx,&release_pad[slot].ly,&release_pad[slot].rx,&release_pad[slot].ry};
            const unsigned direction=source-17,axis=direction/2;
            const bool positive=bool(direction%2)!=bool(axis%2);
            if((values[axis]>0)==positive)*held[axis]=values[axis];
        }
    };
    for(unsigned action:{0u,1u,2u,3u,4u,5u,6u,7u,11u,12u,13u,14u,15u}){
        for(unsigned source:profile.controller[action])block(source,false);
        if(keys)for(unsigned source:profile.keyboard[action])block(source,true);
    }
    for(unsigned device=keys?0:1;device<2;++device){
        for(unsigned source:profile.spin_binding[device])block(source,!device);
        for(unsigned source:profile.health_pack[device])block(source,!device);
        for(unsigned source:profile.scope_zoom[device])block(source,!device);
    }
    if(keys){
        for(unsigned source:profile.keyboard[24])block(source,true);
        for(unsigned source:profile.previous_firearm)block(source,true);
        for(unsigned source:profile.heal_partner)block(source,true);
        keyboard_wheel_clear();order_phase=order_buttons=0;order_held=false;dx=dy=spin_dx=spin_dy=0;
    }
}
static void WeaponWheelFilter(unsigned slot,input::Pad& pad){
    if(!WeaponWheelBlocks(slot))return;
    // Movement, crouch, objectives and pause stay available while choosing.
    pad.buttons&=16u|32u|64u;
    std::memset(pad.analog,0,sizeof pad.analog);pad.rx=pad.ry=0;
    if(KeyboardPort()==int(slot)){firearm_sample_direction=0;controller_reload_sample=false;}
}

namespace {
trial_controls::CaptureGate controls_capture[2];
unsigned second_capture_port=0;
unsigned KeyboardCapturePad(){
    // In co-op the other player's held pad must not block a new key binding.
    return trial_coop::Active()?0:trial_controls::ControllerSource(last_pad[0]);
}
unsigned RawKeyboardSource(unsigned released=0){
    for(unsigned key=1;key<256;++key){
        if(key==released||key==VK_SHIFT||key==VK_CONTROL||key==VK_MENU)continue;
        if(GetAsyncKeyState(key)&0x8000)return key;
    }
    return 0;
}
bool ActionSourceDown(unsigned slot,bool gated=false){
    unsigned source=xbox_KeyboardBinding(0,slot);
    if(source>=UCRR_KEYBOARD_WHEEL_UP){
        AcquireSRWLockShared(&keyboard_wheel_lock);const bool down=source==keyboard_wheel_active;
        ReleaseSRWLockShared(&keyboard_wheel_lock);return down;
    }
    return source&&source<256&&(gated?keyboard_key_down(source):(GetAsyncKeyState(source)&0x8000)!=0);
}
void ControlsCaptureMessage(UINT msg,WPARAM wp,LPARAM lp=0){
    if((msg==WM_ACTIVATEAPP&&!wp)||msg==WM_KILLFOCUS){
        for(auto& capture:controls_capture)capture.Cancel();
        return;
    }
    auto& capture=controls_capture[0];
    if(!capture.active||capture.device||!focused())return;
    unsigned source=0;bool down=false;
    switch(msg){
    case WM_KEYDOWN:case WM_SYSKEYDOWN:case WM_KEYUP:case WM_SYSKEYUP:
        down=msg==WM_KEYDOWN||msg==WM_SYSKEYDOWN;
        if(down&&(uint64_t(lp)&(1ull<<30)))return;
        source=unsigned(wp);
        if(source==VK_CONTROL)source=(lp&(1LL<<24))?VK_RCONTROL:VK_LCONTROL;
        if(source==VK_MENU)source=(lp&(1LL<<24))?VK_RMENU:VK_LMENU;
        if(source==VK_SHIFT)source=MapVirtualKey(unsigned(lp>>16)&255,MAPVK_VSC_TO_VK_EX);
        if(source==VK_ESCAPE&&down){capture.Cancel();return;}
        if(!source||source>=256)return;
        break;
    case WM_LBUTTONDOWN:case WM_LBUTTONUP:source=VK_LBUTTON;down=msg==WM_LBUTTONDOWN;break;
    case WM_RBUTTONDOWN:case WM_RBUTTONUP:source=VK_RBUTTON;down=msg==WM_RBUTTONDOWN;break;
    case WM_MBUTTONDOWN:case WM_MBUTTONUP:source=VK_MBUTTON;down=msg==WM_MBUTTONDOWN;break;
    case WM_XBUTTONDOWN:case WM_XBUTTONUP:
        source=GET_XBUTTON_WPARAM(wp)==XBUTTON1?VK_XBUTTON1:VK_XBUTTON2;down=msg==WM_XBUTTONDOWN;break;
    case WM_MOUSEWHEEL:{
        const int wheel=GET_WHEEL_DELTA_WPARAM(wp);
        if(wheel)capture.Wheel(wheel>0?256:257);
        return;
    }
    default:return;
    }
    // A complete tap may occur between guest pad polls; retain its press edge.
    if(down)capture.Press(source);
    else if(!capture.armed)capture.Sample(RawKeyboardSource(source),KeyboardCapturePad(),true);
}
}
namespace trial_controls {
void BeginCapture(unsigned device,unsigned player){
    std::lock_guard guard(input_lock);
    if(player>=2)return;
    controls_capture[player].Cancel();
    if(device<=1&&(!player||device==1)){
        if(player)second_capture_port=trial_coop::Active()||last_pad[1].connected?1:0;
        controls_capture[player].Begin(device);AllowControllerDeadzone(player,0);TrialRagdollDragInput(player,false);
        if(!device)controls_capture[player].Sample(RawKeyboardSource(),KeyboardCapturePad(),focused());
    }
}
void CancelCapture(unsigned player){std::lock_guard guard(input_lock);if(player<2)controls_capture[player].Cancel();}
unsigned TakeCapture(unsigned player){
    std::lock_guard guard(input_lock);
    if(player>=2)return 0;
    auto& capture=controls_capture[player];
    if(capture.active&&!capture.armed&&!capture.device)
        capture.Sample(RawKeyboardSource(),KeyboardCapturePad(),focused());
    return capture.Take();
}
bool CaptureWaiting(unsigned player){std::lock_guard guard(input_lock);return player<2&&controls_capture[player].active;}
}

void TrialMenuRightButton(bool down){
    std::lock_guard guard(input_lock);
    if(trial_coop::PauseBlocksKeyboard()){menu_right_down=menu_right_pending=false;return;}
    if(!down){menu_right_down=false;return;}
    if(menu_right_down)return;
    menu_right_down=true;
    if(focused()&&!intro_gate.owner&&(menu_mode||TrialGraphicsOpen())){
        menu_right_consumed=true;menu_right_pending=!TrialGraphicsOpen();
    }
}
bool TrialMenuRightBack(){
    std::lock_guard guard(input_lock);
    const bool back=!trial_coop::PauseBlocksKeyboard()&&menu_right_pending&&focused()&&menu_mode&&!TrialGraphicsOpen()&&!intro_gate.owner;
    menu_right_pending=false;
    if(!(GetAsyncKeyState(VK_RBUTTON)&0x8000)){menu_right_down=false;menu_right_consumed=false;}
    return back;
}
void TrialIntroMovie(uint32_t owner,uint32_t kind,bool opening,bool ready){
    std::lock_guard guard(input_lock);
    if(owner){trial_controls::SuspendControllerDeadzones();menu_key_taps.Clear();for(unsigned slot=0;slot<2;++slot){TrialRagdollDragInput(slot,false);trial_weapon_wheel::Cancel(slot);}}
    intro_gate.Context(owner,kind,opening,ready);
    if(owner)click_pending=false;
}
bool TrialIntroTake(uint32_t owner,unsigned port){
    std::lock_guard guard(input_lock);
    return focused()&&!TrialGraphicsOpen()&&intro_gate.Take(owner,port);
}
void TrialIntroAdvance(float seconds){
    std::lock_guard guard(input_lock);
    if(focused()&&!TrialGraphicsOpen())intro_gate.Advance(seconds);
    else intro_gate.FocusLost();
}
float TrialIntroProgress(){
    std::lock_guard guard(input_lock);
    return focused()&&!TrialGraphicsOpen()?intro_gate.Progress():0;
}
bool TrialIntroPlaying(){std::lock_guard guard(input_lock);return intro_gate.owner!=0;}
void TrialIntroClose(uint32_t owner){
    std::lock_guard guard(input_lock);
    intro_gate.Close(owner);click_pending=false;
}
void TrialTitleContext(bool eligible){
    std::lock_guard guard(input_lock);
    title_gate.Context(eligible&&focused()&&!TrialGraphicsOpen()&&!intro_gate.owner);
}
bool TrialTitleTake(){
    std::lock_guard guard(input_lock);
    return title_gate.Take()&&focused()&&!TrialGraphicsOpen()&&xbox_KeyboardMode();
}
void TrialTitleFinish(){
    std::lock_guard guard(input_lock);
    title_gate.Context(false);
    menu_right_pending=false;
    TrialGraphicsInputChanged();
}

static void ReconcileCapture(){
    bool want=focused()&&gameplay&&!menu_mode&&!TrialGraphicsOpen();
    if(captured!=want){captured=want;dx=dy=0;}
    if(want){RECT r;GetClientRect(game_window,&r);MapWindowPoints(game_window,nullptr,(POINT*)&r,2);ClipCursor(&r);SetCursor(nullptr);}
    else{ClipCursor(nullptr);SetCursor(LoadCursor(nullptr,IDC_ARROW));}
}
void TrialGraphicsInputChanged(){
    std::lock_guard guard(input_lock);
    trial_controls::SuspendControllerDeadzones();
    menu_key_taps.Clear();
    for(unsigned key=1;key<256;++key)release_keys[key]=(GetAsyncKeyState(key)&0x8000)!=0;
    for(unsigned port=0;port<4;++port)release_pad[port]=last_pad[port];
    click_pending=false;dx=dy=0;
    spin_dx=spin_dy=0;spin_tick=0;spin_button_held[0]=spin_button_held[1]=true;
    for(unsigned slot=0;slot<2;++slot){health_gesture[slot].Reset();TrialHealthPackInput(slot,false,false);TrialAimInput(slot,false,false);TrialRagdollDragInput(slot,false);trial_player_actions::Cancel(slot);}
    for(unsigned slot=0;slot<2;++slot){trial_weapon_wheel::Cancel(slot);wheel_was_blocked[slot]=wheel_release_filter[slot]=wheel_input_held[slot]=wheel_wait_release[slot]=false;}
    firearm_direction=firearm_sample_direction=0;controller_reload_sample=false;
    partner_key_held=false;
    order_phase=order_buttons=0;order_held=false;keyboard_wheel_clear();
    xbox_KeyboardConsumeMouseClick(1);
    PostMessage(game_window,kCapture,0,0);
}
void TrialCoopPauseImGuiInput(){
    // Both the window handler and renderer call this before consuming ImGui
    // input. UiLock also protects the owner snapshot shared by those threads.
    std::lock_guard guard(app::UiLock());
    static int previous=-1;
    static bool mouse_was_disabled=false,mouse_blocked=false;
    static bool guide_was_open=false,keyboard_nav_was_enabled=false;
    const int owner=trial_coop::PauseOwner();
    const bool block_mouse=!TrialOnlineGuideOpen()&&(trial_coop::PauseBlocksKeyboard()||(owner<0&&(menu_mode||TrialGraphicsOpen())&&!TrialCoopMenuOpen()&&!xbox_KeyboardMode()));
    if(ImGui::GetCurrentContext()){
        auto& io=ImGui::GetIO();
        if(TrialOnlineGuideOpen()&&!guide_was_open){
            keyboard_nav_was_enabled=(io.ConfigFlags&ImGuiConfigFlags_NavEnableKeyboard)!=0;
            io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;
        }else if(!TrialOnlineGuideOpen()&&guide_was_open&&!keyboard_nav_was_enabled)io.ConfigFlags&=~ImGuiConfigFlags_NavEnableKeyboard;
        guide_was_open=TrialOnlineGuideOpen();
        // Our explicit pad navigation owns X; ImGui's hold-X window switcher does not.
        // The Win32 backend still feeds regular Gamepad keys to the Guide.
        io.ConfigFlags&=~ImGuiConfigFlags_NavEnableGamepad;
        if(block_mouse){
            if(!mouse_blocked)mouse_was_disabled=(io.ConfigFlags&ImGuiConfigFlags_NoMouse)!=0;
            io.ConfigFlags|=ImGuiConfigFlags_NoMouse;
            // Repeats and Win32's polled cursor are not fresh device activity.
            if(owner<0){
                const auto position=io.MousePos;
                io.ClearEventsQueue();io.ClearInputKeys();io.ClearInputMouse();
                // NoMouse hides hover; retain the position for the first stationary click back.
                io.MousePos=position;
            }
        }else if(mouse_blocked&&!mouse_was_disabled)io.ConfigFlags&=~ImGuiConfigFlags_NoMouse;
    }
    mouse_blocked=block_mouse;
    if(owner==previous)return;
    previous=owner;
    if(ImGui::GetCurrentContext()){
        auto& io=ImGui::GetIO();io.ClearEventsQueue();io.ClearInputKeys();io.ClearInputMouse();
    }
    PostMessage(game_window,kPauseRelease,0,0);
}
void TrialInputWindow(void* window){
    std::lock_guard guard(input_lock);game_window=(HWND)window;
    wchar_t path[MAX_PATH];
    if(controller_path(path)){
        mouse_sensitivity=std::clamp(GetPrivateProfileIntW(L"Graphics",L"MouseSensitivity",400,path),1u,1600u);
        mouse_invert=trial_input_profile::Read(path,L"Graphics",L"InvertMouseLook",0,1);
    }
    RAWINPUTDEVICE device{1,2,0,game_window};
    if(!RegisterRawInputDevices(&device,1,sizeof(device)))throw std::runtime_error("Raw mouse registration failed");
}
int TrialMouseActive(){std::lock_guard guard(input_lock);const int slot=KeyboardPort();return captured&&focused()&&slot>=0&&!(slot==1&&TrialCoopPresentation()==2)&&(xbox_KeyboardMode()||(gameplay&&!menu_mode&&!TrialGraphicsOpen()&&!trial_coop::Active()&&trial_controls::MixedInput()));}
void TrialGameplay(){
    std::lock_guard guard(input_lock);
    if(!gameplay){menu_key_taps.Clear();gameplay=true;menu_mode=false;PostMessage(game_window,kCapture,0,0);}
}
void TrialMouseTake(long* x,long* y,unsigned* sensitivity){
    // Raw accumulation is bounded; invert only look, never order/spin gestures.
    std::lock_guard guard(input_lock);*x=dx;*y=mouse_invert?-dy:dy;dx=dy=0;
    if(WeaponWheelBlocks(KeyboardPort()))*x=*y=0;
    *sensitivity=mouse_sensitivity;
}
int TrialSpinSample(float* x,float* y,unsigned player){
    std::lock_guard guard(input_lock);
    if(player>1||(player&&!trial_coop::Active()))return 0;
    const bool keyboard=trial_coop::Active()?trial_coop::Keyboard(player):xbox_KeyboardMode()!=0;
    const bool mixed=!player&&!trial_coop::Active()&&trial_controls::MixedInput();
    const bool down=trial_controls::SpinButtonDown(keyboard,last_pad[player],keyboard?0:player)||
        (mixed&&trial_controls::SpinButtonDown(!keyboard,last_pad[player],player));
    const bool pressed=down&&!spin_button_held[player];spin_button_held[player]=down;
    if(!focused()||!gameplay||menu_mode||TrialGraphicsOpen()||WeaponWheelBlocks(player)||(player&&TrialCoopPresentation()==2)){
        if(keyboard||!trial_coop::Active()){spin_dx=spin_dy=0;spin_tick=0;}
        *x=*y=0;return 1;
    }
    if(trial_controls::SpinMode(player)){
        if(keyboard||!trial_coop::Active()){spin_dx=spin_dy=0;spin_tick=0;}
        *x=pressed?1.f:0.f;*y=0;return pressed?2:1;
    }
    if(!keyboard&&!mixed)return 0;
    const uint64_t now=GetTickCount64();
    if(spin_dx||spin_dy){
        const double length=std::hypot(double(spin_dx),double(spin_dy));
        spin_x=float(spin_dx/length);spin_y=float(-spin_dy/length);spin_tick=now;
    }
    spin_dx=spin_dy=0;
    // Bridge mouse polling gaps, but a stopped gesture expires promptly.
    const bool mouse_gesture=spin_tick&&now-spin_tick<=80;
    if(mixed&&!mouse_gesture)return 0;
    *x=mouse_gesture?spin_x:0;*y=mouse_gesture?spin_y:0;
    return 1;
}
void ucrr_host_menu_mode(int enabled){
    std::lock_guard guard(input_lock);
    if(enabled)trial_controls::SuspendControllerDeadzones();
    if(enabled)for(unsigned slot=0;slot<2;++slot){TrialRagdollDragInput(slot,false);trial_weapon_wheel::Cancel(slot);}
    if(menu_mode!=!!enabled){menu_key_taps.Clear();menu_mode=!!enabled;click_pending=false;dx=dy=0;PostMessage(game_window,kCapture,0,0);}
}
void TrialMenuKeysReset(){std::lock_guard guard(input_lock);menu_key_taps.Clear();}
void TrialMenuKeysBegin(){
    std::lock_guard guard(input_lock);
    menu_key_update=true;
    if(!focused()||TrialGraphicsOpen()||intro_gate.owner)menu_key_taps.Clear();
    menu_key_taps.Begin();
}
void TrialMenuKeysEnd(){
    std::lock_guard guard(input_lock);
    menu_key_taps.End();menu_key_update=false;
}
uint64_t ucrr_host_menu_milliseconds(){return GetTickCount64();}
bool TrialMenuFooterClick(float left,float top,float right,float bottom){
    std::lock_guard guard(input_lock);
    if(trial_coop::PauseBlocksKeyboard()||!xbox_KeyboardMode()||!menu_mode||!focused()||TrialGraphicsOpen()||
       !click_pending||release_keys[VK_LBUTTON]||click_x<left||click_x>right||click_y<top||click_y>bottom)return false;
    click_pending=false;return true;
}
int ucrr_host_menu_pointer(float* x,float* y,int* click){
    std::lock_guard guard(input_lock);*click=0;
    if(trial_coop::PauseBlocksKeyboard()||!xbox_KeyboardMode()||!menu_mode||!focused()||TrialGraphicsOpen()){click_pending=false;return 0;}
    if(!(GetAsyncKeyState(VK_LBUTTON)&0x8000))release_keys[VK_LBUTTON]=false;
    if(release_keys[VK_LBUTTON])click_pending=false;
    RECT r;POINT p;
    if(!GetClientRect(game_window,&r)||!GetCursorPos(&p)||!ScreenToClient(game_window,&p)||r.right<=0||r.bottom<=0)return 0;
    const auto bounds=trial_graphics::ViewBounds(float(r.right),float(r.bottom),true);
    *x=(p.x-bounds.x)*640.f/bounds.width;*y=(p.y-bounds.y)*480.f/bounds.height;
    if(click_pending){*x=click_x;*y=click_y;*click=1;click_pending=false;}
    return *x>=0&&*x<640&&*y>=0&&*y<480;
}
static unsigned OrderDirection(){return std::max(std::abs(order_x),std::abs(order_y))<24?0:std::abs(order_x)>std::abs(order_y)?(order_x<0?4:8):(order_y<0?1:2);}
void xbox_KeyboardSourceEvent(unsigned source,int down){
    if(trial_coop::PauseBlocksKeyboard())return;
    if(down)xbox_KeyboardNoteInput();
    int claimed=0;unsigned mask=keyboard_orders_source_mask(source,&claimed);
    const int slot=KeyboardPort();
    if(!mask||claimed||trial_controls::PreviousFirearmClaims(source)||!captured||slot<0||WeaponWheelBlocks(slot))return;
    if(down&&!order_phase){order_held=true;order_phase=1;order_x=order_y=0;}
    else if(!down&&order_held){order_held=false;order_selection=OrderDirection();}
    dx=dy=0;
}
void xbox_KeyboardWheel(int delta){const int slot=KeyboardPort();if(captured&&slot>=0&&!WeaponWheelBlocks(slot))keyboard_wheel_record(delta);}
void TrialInputPublish(){
    std::lock_guard guard(input_lock);
    // Keep direction with the guest's sampled press, not a later connection poll.
    firearm_direction=firearm_sample_direction;
    if(!focused()||!gameplay||menu_mode||TrialGraphicsOpen()||intro_gate.owner)trial_controls::SuspendControllerDeadzones();
    if(captured&&focused())keyboard_wheel_publish();else keyboard_wheel_clear();
    const int slot=KeyboardPort();
    const bool actions_allowed=slot>=0&&focused()&&!TrialGraphicsOpen()&&!menu_mode&&!intro_gate.OwnsPad(slot,slot)&&
        !WeaponWheelBlocks(slot)&&!(slot==1&&TrialCoopPresentation()==2);
    TrialConversationPublish(slot>=0&&ActionSourceDown(1,actions_allowed),actions_allowed);
    TrialReloadPublish((slot>=0&&ActionSourceDown(0,actions_allowed))||(controller_reload_sample&&!trial_coop::Active()&&trial_controls::MixedInput()),actions_allowed);
    for(unsigned slot=0;slot<2;++slot)trial_weapon_wheel::PublishInput(slot);
    if(!captured||!focused()){keyboard_wheel_clear();order_phase=order_buttons=0;order_held=false;return;}
    order_buttons=0;
    switch(order_phase){case 1:order_buttons=2;order_phase=2;break;case 2:order_phase=3;break;
    case 3:if(!order_held){order_buttons=order_selection;order_phase=4;}break;case 4:order_phase=0;break;}
}
bool TrialInputMessage(void*,uint32_t msg,uintptr_t wp,intptr_t lp,intptr_t* result){
    std::lock_guard guard(input_lock);
    if(!TrialOnlineGuideOpen()&&trial_coop::PauseBlocksMessage(msg)){click_pending=false;dx=dy=0;*result=0;return true;}
    ControlsCaptureMessage(msg,wp,lp);
    if(TrialAudioTraceHotkey(msg,uint32_t(wp),uint64_t(lp),focused(),gameplay&&!menu_mode&&!TrialGraphicsOpen())){
        auto path=(app::ExeDir()/("audio-trace-"+std::to_string(GetTickCount64())+".csv")).string();
        TrialAudioTraceStart(path.c_str());*result=0;return true;
    }
    if(msg==WM_RBUTTONDOWN||msg==WM_RBUTTONUP)TrialMenuRightButton(msg==WM_RBUTTONDOWN);
    if(TrialGraphicsMessage(msg,wp,lp)){click_pending=false;dx=dy=0;*result=0;return true;}
    if(msg==WM_KILLFOCUS||(msg==WM_ACTIVATEAPP&&!wp)){
        trial_controls::SuspendControllerDeadzones();
        menu_key_taps.Clear();
        intro_gate.FocusLost();
        title_gate.Context(false);
        spin_dx=spin_dy=0;spin_tick=0;spin_button_held[0]=spin_button_held[1]=true;
        for(unsigned slot=0;slot<2;++slot){TrialHealthPackInput(slot,false,false);TrialAimInput(slot,false,false);TrialRagdollDragInput(slot,false);trial_player_actions::Cancel(slot);}
        for(unsigned slot=0;slot<2;++slot)trial_weapon_wheel::Cancel(slot);
        menu_right_pending=menu_right_down=false;menu_right_consumed=(GetAsyncKeyState(VK_RBUTTON)&0x8000)!=0;
        captured=false;dx=dy=0;order_phase=order_buttons=0;order_held=false;click_pending=false;keyboard_wheel_clear();ClipCursor(nullptr);
    }
    if(msg==kCapture||msg==WM_SETFOCUS||msg==WM_SIZE)ReconcileCapture();
    if(msg==kPauseRelease){if(GetCapture()==game_window)ReleaseCapture();ReconcileCapture();*result=0;return true;}
    if(msg==WM_SETCURSOR&&LOWORD(lp)==HTCLIENT){ReconcileCapture();*result=TRUE;return true;}
    // Record short taps as well as polled holds. Repeated WM_KEYDOWN cannot
    // produce another edge, and consumed intro clicks never reach a menu row.
    if(msg==WM_KEYDOWN||msg==WM_LBUTTONDOWN||msg==WM_RBUTTONDOWN||
       msg==WM_MBUTTONDOWN||msg==WM_XBUTTONDOWN){
        title_gate.Press(focused(),msg==WM_KEYDOWN&&(uint64_t(lp)&(1ull<<30))!=0);
        if(title_gate.pending)xbox_KeyboardNoteInput();
    }
    if((msg==WM_KEYDOWN||msg==WM_KEYUP)&&wp==VK_RETURN)
        intro_gate.Key(1,msg==WM_KEYDOWN,focused());
    if(msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP)
        intro_gate.Key(2,msg==WM_LBUTTONDOWN,focused());
    if(intro_gate.owner&&(msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP)){
        click_pending=false;xbox_KeyboardConsumeMouseClick(1);*result=0;return true;
    }
    if(msg==WM_KEYDOWN||msg==WM_KEYUP){
        unsigned key=unsigned(wp);
        if(key==VK_CONTROL)key=(lp&(1LL<<24))?VK_RCONTROL:VK_LCONTROL;
        if(key==VK_SHIFT)key=MapVirtualKey(unsigned(lp>>16)&255,MAPVK_VSC_TO_VK_EX);
        if(key<256&&msg==WM_KEYUP)release_keys[key]=false;
        if(msg==WM_KEYUP||!(uint64_t(lp)&(1ull<<30)))xbox_KeyboardSourceEvent(key,msg==WM_KEYDOWN);
        menu_key_taps.Event(key,msg==WM_KEYDOWN,(uint64_t(lp)&(1ull<<30))!=0,
            focused()&&!intro_gate.owner&&!TrialGraphicsOpen()&&key<256&&!release_keys[key]);
    }
    if(msg==WM_LBUTTONDOWN&&menu_mode){
        float x,y;int ignored;
        if(ucrr_host_menu_pointer(&x,&y,&ignored)&&!release_keys[VK_LBUTTON]){click_x=x;click_y=y;click_pending=true;xbox_KeyboardConsumeMouseClick(1);}
    }
    if(msg==WM_INPUT){
        RAWINPUT raw;UINT n=sizeof(raw);
        const int slot=KeyboardPort();
        if(GetRawInputData((HRAWINPUT)lp,RID_INPUT,&raw,&n,sizeof(RAWINPUTHEADER))!=(UINT)-1&&raw.header.dwType==RIM_TYPEMOUSE&&captured&&focused()&&slot>=0&&!(slot==1&&TrialCoopPresentation()==2)){
            const unsigned downs[]={RI_MOUSE_LEFT_BUTTON_DOWN,RI_MOUSE_RIGHT_BUTTON_DOWN,RI_MOUSE_MIDDLE_BUTTON_DOWN,RI_MOUSE_BUTTON_4_DOWN,RI_MOUSE_BUTTON_5_DOWN};
            const unsigned ups[]={RI_MOUSE_LEFT_BUTTON_UP,RI_MOUSE_RIGHT_BUTTON_UP,RI_MOUSE_MIDDLE_BUTTON_UP,RI_MOUSE_BUTTON_4_UP,RI_MOUSE_BUTTON_5_UP};
            const unsigned sources[]={VK_LBUTTON,VK_RBUTTON,VK_MBUTTON,VK_XBUTTON1,VK_XBUTTON2};
            for(unsigned i=0;i<5;i++)if(raw.data.mouse.usButtonFlags&downs[i])xbox_KeyboardSourceEvent(sources[i],1);
            if(!(raw.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)){
                if(raw.data.mouse.lLastX||raw.data.mouse.lLastY)xbox_KeyboardNoteInput();
                auto add=[](long a,long b){return long(std::clamp(int64_t(a)+b,int64_t(-1000000),int64_t(1000000)));};
                if(trial_weapon_wheel::MouseDelta(float(raw.data.mouse.lLastX),float(raw.data.mouse.lLastY))){dx=dy=spin_dx=spin_dy=0;}
                else if(order_held){order_x=add(order_x,raw.data.mouse.lLastX);order_y=add(order_y,raw.data.mouse.lLastY);}
                else{dx=add(dx,raw.data.mouse.lLastX);dy=add(dy,raw.data.mouse.lLastY);
                    spin_dx=add(spin_dx,raw.data.mouse.lLastX);spin_dy=add(spin_dy,raw.data.mouse.lLastY);}
            }
            if(raw.data.mouse.usButtonFlags&RI_MOUSE_WHEEL)xbox_KeyboardWheel((SHORT)raw.data.mouse.usButtonData);
            for(unsigned i=0;i<5;i++)if(raw.data.mouse.usButtonFlags&ups[i])xbox_KeyboardSourceEvent(sources[i],0);
        }
    }
    return false;
}
void TrialInputPad(int port,input::Pad& pad){
    std::lock_guard guard(input_lock);
    if(port<0||port>=4)return;
    trial_controls::BeginControllerSample(unsigned(port));
    const bool controller_connected=pad.connected;
    const int keyboard_slot=KeyboardPort();
    const bool keyboard_port=port==keyboard_slot;
    if(keyboard_port||(!port&&keyboard_slot<0)){firearm_sample_direction=0;controller_reload_sample=false;}
    // Revoke an old drag on unplug, while keeping the keyboard available.
    if(port<2&&last_pad[port].connected&&!controller_connected){
        TrialRagdollDragInput(port,false);
        if(!wheel_keyboard[port])trial_weapon_wheel::Cancel(unsigned(port));
    }
    last_pad[port]=pad;
    if(port<2&&(!focused()||!gameplay||menu_mode||TrialGraphicsOpen()||intro_gate.owner||
       controls_capture[port].active||!trial_coop::PauseAllowsPlayer(unsigned(port))||
       TrialCoopPresentation()==2||(!keyboard_port&&(!trial_coop::Active()||!controller_connected))))
        trial_weapon_wheel::Cancel(unsigned(port));
    const int pause_owner=trial_coop::PauseOwner();
    if(input_pause_owner!=pause_owner){input_pause_owner=pause_owner;TrialGraphicsInputChanged();}
    auto health_use=TrialHealthPackUse::None;
    if(port<2){
        const bool allowed=trial_health::enabled&&controller_connected&&focused()&&gameplay&&!menu_mode&&!TrialGraphicsOpen()&&
            !intro_gate.owner&&!controls_capture[port].active&&trial_coop::PauseAllowsPlayer(port)&&
            (!port||trial_coop::Active())&&TrialCoopPresentation()!=2;
        const auto status=TrialHealthPackSnapshot(port);
        health_use=health_gesture[port].Update((pad.buttons&2)!=0,allowed,status.visible&&(status.can_revive||status.can_heal_partner),GetTickCount64());
    }
    if(!trial_coop::PauseAllowsPlayer(unsigned(port))){
        if(port<2){TrialHealthPackInput(port,false,false);TrialAimInput(port,false,false);TrialRagdollDragInput(port,false);trial_player_actions::Cancel(port);}
        const bool connected=pad.connected||keyboard_port;pad={};pad.connected=connected;return;
    }
    if(keyboard_port)for(unsigned key=1;key<256;++key)
        if(release_keys[key]&&!(GetAsyncKeyState(key)&0x8000))release_keys[key]=false;
    for(unsigned player=0;player<2;++player){
        // Keep capture on its original device until it finishes or disconnects.
        auto& capture=controls_capture[player];
        const unsigned capture_port=!capture.device?unsigned(keyboard_slot):player?second_capture_port:0;
        if(unsigned(port)!=capture_port||!capture.active)continue;
        // A chord cancels capture without reserving any single bindable button.
        if((capture.device&&!pad.connected)||(focused()&&(pad.buttons&48)==48))capture.Cancel();
        else capture.Sample(!player&&keyboard_port?RawKeyboardSource():0,trial_controls::ControllerSource(pad),focused());
    }
    const bool menu_right_back=keyboard_port&&TrialMenuRightBack();
    if(keyboard_port)pad.connected=true;
    intro_gate.Pad(port,pad.buttons,pad.analog,focused());
    if(port==0){
        unsigned intro_keys=((GetAsyncKeyState(VK_RETURN)&0x8000)?1u:0u)|
                            ((GetAsyncKeyState(VK_LBUTTON)&0x8000)?2u:0u);
        // Preserve the configured A/Start keys as well as the PC skip inputs.
        for(unsigned action:{0u,8u})for(unsigned slot=0;slot<2;++slot){
            unsigned key=xbox_KeyboardBinding(action,slot);
            // Intro release guards must not feed retained menu taps back into themselves.
            if(key&&key<256&&(GetAsyncKeyState(key)&0x8000))intro_keys|=4;
        }
        intro_gate.Keyboard(intro_keys,focused());
    }
    const int menu_port=trial_coop::PauseOwner()==1?1:0;
    if(port==0)roll_call::sticks=focused()&&controller_connected?
        uint64_t(uint16_t(pad.lx))|(uint64_t(uint16_t(pad.ly))<<16)|
        (uint64_t(uint16_t(pad.rx))<<32)|(uint64_t(uint16_t(pad.ry))<<48):0;
    if(port==0)roll_call::buttons=focused()&&controller_connected?
        ((pad.analog[7]>30?1u:0u)|(pad.analog[6]>30?2u:0u)|(pad.analog[2]>30?4u:0u)|
         (pad.analog[3]>30?8u:0u)|(pad.buttons&0xf0u)):0; // Start, Back and both stick clicks.
    if(port==menu_port){
        const bool objectives=focused()&&!controls_capture[port].active&&
            (trial_controls::ObjectivesDown(false,pad,unsigned(port),false)||
             (keyboard_port&&trial_controls::ObjectivesDown(true,pad,0,true)));
        TrialFrontendObjectivesInput(objectives);
    }
    if((port==menu_port||(port==1&&TrialCoopMenuOpen()))&&focused())
        TrialCoopMenuPad(controller_connected,pad.buttons|(pad.analog[2]>30?0x100u:0u)|(pad.analog[3]>30?0x200u:0u),pad.analog[0],pad.analog[1],pad.lx,pad.ly,unsigned(port));
    if(TrialGraphicsOpen()){
        if(port<2){TrialHealthPackInput(port,false,false);TrialAimInput(port,false,false);TrialRagdollDragInput(port,false);trial_player_actions::Cancel(port);}
        bool connected=pad.connected;pad={};pad.connected=connected;return;
    }
    // Consume only controls held across the handoff; drift must not lock other inputs.
    auto& held=release_pad[port];
    held.buttons&=pad.buttons;pad.buttons&=~held.buttons;
    for(unsigned i=0;i<8;++i){
        if(pad.analog[i]<=30)held.analog[i]=0;
        if(held.analog[i]>30)pad.analog[i]=0;
    }
    auto axis=[](auto& value,auto& blocked,int deadzone){
        if(std::abs(int(value))<=deadzone||(value<0)!=(blocked<0))blocked=0;
        if(std::abs(int(blocked))>deadzone)value=0;
    };
    axis(pad.lx,held.lx,7849);axis(pad.ly,held.ly,7849);
    axis(pad.rx,held.rx,8689);axis(pad.ry,held.ry,8689);
    if(intro_gate.OwnsPad(port,keyboard_slot)){
        if(port<2){TrialHealthPackInput(port,false,false);TrialAimInput(port,false,false);TrialRagdollDragInput(port,false);trial_player_actions::Cancel(port);}
        bool connected=pad.connected;pad={};pad.connected=connected;return;
    }
    if(port==1&&trial_coop::Active()&&gameplay&&!menu_mode&&TrialCoopPresentation()==2){
        // The original cinematic controls P1. P2 shares that camera and must
        // not move or fire unseen, but its configured Pause still works.
        TrialHealthPackInput(1,false,false);
        TrialAimInput(1,false,false);TrialRagdollDragInput(1,false);trial_player_actions::Cancel(1);
        auto pause=pad;trial_controls::Remap(pause,1);
        if(keyboard_port){
            if(keyboard_key_down(VK_ESCAPE)){pause.buttons|=16u;escape_pause_held=true;}
            for(unsigned slot=0;slot<2;++slot){
                const unsigned key=xbox_KeyboardBinding(8,slot);
                if(key&&key!=VK_RETURN&&key<256&&keyboard_key_down(key))pause.buttons|=16u;
            }
            dx=dy=spin_dx=spin_dy=0;order_phase=order_buttons=0;order_held=false;
            keyboard_wheel_clear();menu_key_taps.Clear();
        }
        release_pad[1]=last_pad[1];
        spin_button_held[1]=trial_controls::SpinButtonDown(keyboard_port,last_pad[1],keyboard_port?0:1);
        const bool connected=pad.connected;pad={};pad.connected=connected;
        pad.buttons=pause.buttons&16u;return;
    }
    if(port<2){
        const bool wheel_allowed=focused()&&gameplay&&!menu_mode&&!intro_gate.owner&&!controls_capture[port].active&&
            TrialCoopPresentation()!=2&&(keyboard_port||(trial_coop::Active()&&controller_connected));
        const bool keyboard_guns=keyboard_port&&trial_controls::WeaponWheelDown(true,pad,0,captured);
        const bool controller_guns=controller_connected&&trial_controls::WeaponWheelDown(false,pad,unsigned(port));
        const bool keyboard_melee=keyboard_port&&trial_controls::MeleeWheelDown(true,pad,0,captured);
        const bool controller_melee=controller_connected&&trial_controls::MeleeWheelDown(false,pad,unsigned(port));
        const bool guns=keyboard_guns||controller_guns,melee=keyboard_melee||controller_melee,wheel_down=guns||melee;
        if(!wheel_input_held[port]&&wheel_down){
            wheel_kind[port]=melee?trial_weapon_wheel::Kind::MeleeThrowables:trial_weapon_wheel::Kind::Guns;
            wheel_keyboard[port]=melee?keyboard_melee:keyboard_guns;
        }
        const bool held_melee=wheel_kind[port]==trial_weapon_wheel::Kind::MeleeThrowables;
        const bool owner_down=wheel_keyboard[port]?(held_melee?keyboard_melee:keyboard_guns):(held_melee?controller_melee:controller_guns);
        // Overlapping wheel inputs or a source handoff must not equip a stale choice.
        if((guns&&melee)||(wheel_input_held[port]&&wheel_down&&!owner_down))wheel_wait_release[port]=true;
        if(wheel_wait_release[port])trial_weapon_wheel::Cancel(unsigned(port));
        if(!wheel_down)wheel_wait_release[port]=false;
        trial_weapon_wheel::Input(unsigned(port),wheel_down,wheel_allowed&&!wheel_wait_release[port],wheel_keyboard[port],
            float(pad.rx)/32768.f,-float(pad.ry)/32768.f,wheel_kind[port]);
        wheel_input_held[port]=wheel_down;
        const bool blocked=trial_weapon_wheel::Blocked(unsigned(port));
        wheel_release_filter[port]=wheel_was_blocked[port]&&!blocked;
        if(wheel_release_filter[port])WeaponWheelReleaseGuard(unsigned(port));
        wheel_was_blocked[port]=blocked;
        const bool allowed=focused()&&gameplay&&!menu_mode&&!controls_capture[port].active&&
            (!port||trial_coop::Active())&&!WeaponWheelBlocks(unsigned(port));
        if(WeaponWheelBlocks(unsigned(port))){
            health_use=TrialHealthPackUse::None;health_gesture[port].Reset();
            if(keyboard_port){dx=dy=spin_dx=spin_dy=0;order_phase=order_buttons=0;order_held=false;keyboard_wheel_clear();}
        }
        auto health_pad=pad;health_pad.buttons&=~2u; // Physical Down is reserved for the two health gestures.
        const bool down=trial_controls::HealthPackDown(false,health_pad,port)||
            (keyboard_port&&trial_controls::HealthPackDown(true,pad,0,captured));
        TrialHealthPackInput(port,down,allowed&&trial_health::enabled);
        if(keyboard_port){
            const bool partner_down=trial_controls::HealPartnerDown(captured);
            if(partner_down&&!partner_key_held&&allowed&&trial_health::enabled&&TrialCoopPresentation()!=2)
                TrialHealthPackRequest(port,TrialHealthPackUse::Partner);
            partner_key_held=partner_down;
        }
        if(health_use!=TrialHealthPackUse::None)TrialHealthPackRequest(port,health_use);
        if(health_gesture[port].Consumed())pad.buttons&=~2u;
        const bool cycle=trial_controls::ScopeZoomDown(false,pad,port)||
            (keyboard_port&&trial_controls::ScopeZoomDown(true,pad,0,captured));
        TrialAimInput(port,cycle,allowed&&TrialCoopPresentation()!=2);
        TrialRagdollDragInput(port,allowed&&!intro_gate.owner&&TrialCoopPresentation()!=2&&(keyboard_port||controller_connected));
        const bool walk=trial_controls::WalkDown(false,pad,port)||(keyboard_port&&trial_controls::WalkDown(true,pad,0,captured));
        const bool hud=trial_controls::HudToggleDown(false,pad,port)||(keyboard_port&&trial_controls::HudToggleDown(true,pad,0,captured));
        trial_player_actions::Update(port,walk,hud,trial_controls::WalkMode(port),allowed&&TrialCoopPresentation()!=2);
    }
    // Keep menu navigation on the physical controller; remaps apply to the
    // original gameplay slots before keyboard/mouse contributions are merged.
    if(gameplay&&!menu_mode)trial_controls::Remap(pad,trial_coop::Active()&&port==1?1:0);
    if(port<2&&!keyboard_port&&controller_connected&&focused()&&gameplay&&!menu_mode&&!controls_capture[port].active&&trial_coop::Active())
        trial_controls::AllowControllerDeadzone(unsigned(port),WeaponWheelBlocks(unsigned(port))?3u:15u);
    if(!keyboard_port||!focused()){WeaponWheelFilter(unsigned(port),pad);return;}
    controller_reload_sample=gameplay&&!menu_mode&&pad.analog[0]>30;
    if(pad.buttons||std::abs(int(pad.rx))>8689||std::abs(int(pad.ry))>8689)InterlockedExchange(&keyboard_mode,0);
    if(menu_key_update)menu_key_taps.GuestPortPolled(0); // Only the keyboard owner's poll acknowledges taps.
    XBOX_GAMEPAD keys;
    const bool menu_keyboard=!menu_mode||xbox_KeyboardMode();
    const unsigned keyboard_axes=menu_keyboard?keyboard_apply_bindings(&keys,captured):0;
    const bool mixed=gameplay&&!menu_mode&&!trial_coop::Active()&&trial_controls::MixedInput();
    if(menu_mode&&menu_keyboard){const bool connected=pad.connected;pad={};pad.connected=connected;}
    keys.wButtons|=order_buttons;
    // Gameplay A is interaction; the qualified manual-reload query reads its own edge.
    if(gameplay&&!menu_mode)keys.bAnalogButtons[0]=ActionSourceDown(1,true)?255:0;
    if(gameplay&&!menu_mode){
        const bool next=keys.bAnalogButtons[2]!=0,previous=trial_controls::PreviousFirearmDown(captured);
        const int direction=int(next)-int(previous);
        keys.bAnalogButtons[2]=direction?255:0;
        firearm_sample_direction=pad.analog[2]>30?1:direction;
        if(previous)xbox_KeyboardNoteInput();
    }
    // CONTROL capped the title-facing stick magnitude in ucrr_host_stick_axis.
    // Keep keyboard movement within that circle before merging physical input;
    // full strength on both digital axes otherwise requests sqrt(2) movement.
    if(gameplay&&!menu_mode&&keys.sThumbLX&&keys.sThumbLY){
        keys.sThumbLX=SHORT(keys.sThumbLX*0.7071067811865475f);
        keys.sThumbLY=SHORT(keys.sThumbLY*0.7071067811865475f);
    }
    const bool escape=menu_keyboard&&keyboard_key_down(VK_ESCAPE);
    if(!escape)escape_pause_held=false;
    if(gameplay&&!menu_mode){
        // Enter stays menu-only; a rebound Start key may pause as well as the
        // fixed Escape shortcut, without changing physical controller Start.
        keys.wButtons&=~16;
        for(unsigned slot=0;slot<2;++slot){
            const unsigned source=xbox_KeyboardBinding(8,slot);
            if(source&&source!=VK_RETURN&&source<256&&keyboard_key_down(source))keys.wButtons|=16;
            if(source>=256&&source==keyboard_wheel_active)keys.wButtons|=16;
        }
        if(escape){keys.wButtons|=16;escape_pause_held=true;}
    }else if(escape&&!escape_pause_held)keys.bAnalogButtons[1]=255;
    // Original modal screens consume A, not Start. Keep Enter as menu confirm.
    if(menu_mode&&menu_keyboard&&keyboard_key_down(VK_RETURN))keys.bAnalogButtons[0]=255;
    if(menu_keyboard&&menu_right_back)keys.bAnalogButtons[1]=255;
    pad.buttons|=keys.wButtons;
    for(unsigned i=0;i<8;i++)pad.analog[i]=std::max(pad.analog[i],keys.bAnalogButtons[i]);
    if(keys.sThumbLX||(mixed&&(keyboard_axes&1)))pad.lx=keys.sThumbLX;if(keys.sThumbLY||(mixed&&(keyboard_axes&2)))pad.ly=keys.sThumbLY;
    if(keys.sThumbRX||(mixed&&(keyboard_axes&4)))pad.rx=keys.sThumbRX;if(keys.sThumbRY||(mixed&&(keyboard_axes&8)))pad.ry=keys.sThumbRY;
    // Mixed input preserves pad-owned axes; keyboard overrides never receive a stick curve.
    if(!port&&controller_connected&&gameplay&&!menu_mode&&!controls_capture[0].active)
        trial_controls::AllowControllerDeadzone(0,(mixed?(15u&~keyboard_axes):(TrialGameplayKeyboardMode()?0:15))&
            (WeaponWheelBlocks(0)?3u:15u));
    WeaponWheelFilter(unsigned(port),pad);
}
int TrialFirearmDirection(){
    std::lock_guard guard(input_lock);
    return focused()&&gameplay&&!menu_mode&&!TrialGraphicsOpen()?firearm_direction:0;
}
