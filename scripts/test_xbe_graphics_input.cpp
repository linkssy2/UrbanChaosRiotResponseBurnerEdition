#include "xbe_player_actions.h"
// Actual staged pad adapter plus the existing keyboard binding implementation.
// Only physical input/focus/window messaging are substituted; no ImGui mock.
#undef NDEBUG
#define NOMINMAX
#include "xbe_roll_call.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include "core/input.h"
#include "xbe_controls.h"
#include "xbe_weapon_wheel.h"
#include "xbe_health_packs.h"
#include "xbe_health_settings.h"
#include "xbe_controls_capture.h"
#include "xbe_coop.h"
#include "xbe_coop_pause.h"
#include "scripts/xbe_pc_prompts.h"
#include "scripts/xbe_intro_skip.h"
#include "scripts/xbe_menu_key_taps.h"

namespace {
// GENERATED_STATE
bool test_focused=true,test_open=false;
unsigned test_presentation=0;
unsigned TrialCoopPresentation(){return test_presentation;}
bool physical_keys[256]={};
unsigned key_queries[256]={};
unsigned capture_posts=0;
bool conversation_down=false,conversation_enabled=false;
bool reload_down=false,reload_enabled=false;
bool health_down[2]{},health_allowed[2]{};
TrialHealthPackStatus test_health_status[2]{};
TrialHealthPackUse requested_health[2]{};unsigned health_requests[2]{};
uint64_t test_ticks=1000;
uint64_t TestTicks(){return test_ticks;}
struct WheelInput {bool down=false,allowed=false,keyboard=false;float x=0,y=0;trial_weapon_wheel::Kind kind=trial_weapon_wheel::Kind::Guns;};
WheelInput wheel_inputs[2];
bool test_wheel_blocked[2]{},test_wheel_mouse=false;
unsigned wheel_publications[2]{};
float wheel_mouse_x=0,wheel_mouse_y=0;

bool aim_cycle[2]{},aim_allowed[2]{};
void TrialAimInput(unsigned slot,bool down,bool allowed){assert(slot<2);aim_cycle[slot]=down;aim_allowed[slot]=allowed;}
bool drag_allowed[2]{};
unsigned drag_cancellations[2]{};
void TrialRagdollDragInput(unsigned slot,bool allowed){
    assert(slot<2);if(drag_allowed[slot]&&!allowed)++drag_cancellations[slot];drag_allowed[slot]=allowed;
}
void TrialReloadPublish(bool down,bool enabled){reload_down=down;reload_enabled=enabled;}
void TrialConversationPublish(bool down,bool enabled){conversation_down=down;conversation_enabled=enabled;}
bool focused(){return test_focused;}
bool TrialGraphicsOpen(){return test_open;}
void TrialFrontendPad(uint32_t,uint8_t,uint8_t,int16_t,int16_t){}
bool menu_pad_connected=false;unsigned menu_pad_buttons=0,menu_pad_calls=0,menu_pad_port=0;
bool coop_menu_open=false;
bool objectives_down=false;
void TrialFrontendObjectivesInput(bool down){objectives_down=down;}
bool TrialCoopMenuOpen(){return coop_menu_open;}
void TrialCoopMenuPad(bool connected,uint32_t buttons,uint8_t,uint8_t,int16_t,int16_t,unsigned port){
    menu_pad_port=port;menu_pad_connected=connected;menu_pad_buttons=buttons;++menu_pad_calls;
}
SHORT TestAsyncKeyState(int key){if(key>0&&key<256){++key_queries[key];return physical_keys[key]?SHORT(0x8000):0;}return 0;}
// GENERATED_KEY_DOWN
int controller_path(wchar_t*){return 0;}
BOOL TestPostMessage(HWND,UINT,WPARAM,LPARAM){++capture_posts;return TRUE;}
}
TrialHealthPackStatus TrialHealthPackSnapshot(unsigned slot){return test_health_status[slot];}
void TrialHealthPackRequest(unsigned slot,TrialHealthPackUse use){requested_health[slot]=use;++health_requests[slot];}
void TrialHealthPackInput(unsigned slot,bool down,bool allowed){assert(slot<2);health_down[slot]=down;health_allowed[slot]=allowed;}
// The core/native fixture owns wheel state transitions; this fixture checks the real adapter.
namespace trial_weapon_wheel {
void Input(unsigned slot,bool down,bool allowed,bool keyboard,float x,float y,Kind kind){
    assert(slot<2);wheel_inputs[slot]={down,allowed,keyboard,x,y,kind};
    if(!allowed)test_wheel_blocked[slot]=false;
}
bool Blocked(unsigned slot){return slot<2&&test_wheel_blocked[slot];}
void Cancel(unsigned slot){assert(slot<2);test_wheel_blocked[slot]=false;}
void PublishInput(unsigned slot){assert(slot<2);++wheel_publications[slot];}
bool MouseDelta(float x,float y){wheel_mouse_x=x;wheel_mouse_y=y;return test_wheel_mouse;}
}
#define GetAsyncKeyState TestAsyncKeyState
#define GetTickCount64 TestTicks
#undef PostMessage
#define PostMessage TestPostMessage
#define xbox_KeyboardMode TrialGameplayKeyboardMode
#include "xbe_keyboard_bindings.inc"
#undef xbox_KeyboardMode
// GENERATED_KEYBOARD_MODE
#include "xbe_controls_backend.inc"

// GENERATED_CONTROLS
// GENERATED_WHEEL_INPUT
// GENERATED_CHANGED
// GENERATED_RIGHT_BACK
// GENERATED_PUBLISH
// GENERATED_MENU_KEYS
// GENERATED_PAD
// GENERATED_CONTROL_STICK

static UINT TestRawInput(HRAWINPUT handle,UINT command,void* data,UINT* size,UINT header){
    assert(command==RID_INPUT&&*size==sizeof(RAWINPUT)&&header==sizeof(RAWINPUTHEADER));
    std::memcpy(data,handle,sizeof(RAWINPUT));return sizeof(RAWINPUT);
}
#define GetRawInputData TestRawInput
namespace trial_graphics {
struct ViewRect{float x,y,width,height;};
static ViewRect ViewBounds(float width,float height,bool){return {0,0,width,height};}
}
// GENERATED_MOUSE_HOST
#undef GetRawInputData
static uint8_t mouse_guest[0x12000]{};
static double zoom_scale=1;
static double TrialAimZoomScale(const uint8_t*,uint32_t){return zoom_scale;}
static bool menu_pointer_readable(uint32_t at,uint32_t bytes){return at>=0x10000&&at<=sizeof mouse_guest&&bytes<=sizeof mouse_guest-at;}
static uint32_t TrialCoopPlayer(unsigned slot){return slot==1&&trial_coop::Active()?0x11000:0;}
#define MEM32(a) (*reinterpret_cast<uint32_t*>(mouse_guest+uint32_t(a)))
#define MEMF(a) (*reinterpret_cast<float*>(mouse_guest+uint32_t(a)))
using std::isfinite;
#include "pc_mouse_rotation.h"
// GENERATED_MOUSE_OWNER
static void TestGuestMouse(uint32_t object){
    auto* base=mouse_guest;
    const uint32_t g_ebx=object;
    switch(26){
// GENERATED_MOUSE_GUEST
    }
}

static bool Neutral(const input::Pad& p){
    if(p.buttons||p.lx||p.ly||p.rx||p.ry)return false;
    for(auto value:p.analog)if(value)return false;
    return true;
}
static input::Pad Poll(int port,input::Pad p={}){
    // Physical keyboard state changes in this fixture stand in for Win32 messages.
    static bool observed_keys[256]{};
    for(unsigned key=1;key<256;++key)if(observed_keys[key]!=physical_keys[key]){
        observed_keys[key]=physical_keys[key];
        if(!trial_coop::PauseBlocksKeyboard())TrialPointerMessage(physical_keys[key]?WM_KEYDOWN:WM_KEYUP,key,0);
    }
    TrialInputPad(port,p);return p;
}
static void TestMenuRightButton(bool down){
    static bool previous=false;
    if(down&&!previous&&!trial_coop::PauseBlocksKeyboard())TrialPointerMessage(WM_RBUTTONDOWN,0,0);
    previous=down;TrialMenuRightButton(down);
}
static void ReleaseAll(){
    std::memset(physical_keys,0,sizeof(physical_keys));test_open=false;test_focused=true;
    for(int port=0;port<4;++port)Poll(port);
}
static void Open(){
    ReleaseAll();test_open=true;captured=true;menu_mode=false;gameplay=true;
    dx=71;dy=-33;click_pending=true;order_phase=2;order_buttons=1;order_held=true;
    keyboard_wheel_record(WHEEL_DELTA);keyboard_wheel_publish();
    const unsigned posts=capture_posts;TrialGraphicsInputChanged();
    assert(!dx&&!dy&&!click_pending&&!order_phase&&!order_buttons&&!order_held);
    assert(!keyboard_wheel_active&&!keyboard_wheel_count&&capture_posts==posts+1);
}
static void Close(){test_open=false;TrialGraphicsInputChanged();}
static input::Pad Controller(unsigned control){
    input::Pad p;p.connected=true;
    switch(control){
        case 0:p.buttons=1;break;
        case 1:p.buttons=16;break;
        case 2:p.analog[0]=255;break;
        case 3:p.analog[7]=255;break;
        case 4:p.lx=30000;break;
        case 5:p.lx=-30000;break;
        case 6:p.ly=30000;break;
        case 7:p.ly=-30000;break;
        case 8:p.rx=30000;break;
        case 9:p.rx=-30000;break;
        case 10:p.ry=30000;break;
        case 11:p.ry=-30000;break;
    }
    return p;
}
static void CheckCaptureMessages(){
    const auto reset=[](){
        trial_controls::CancelCapture(0);trial_controls::CancelCapture(1);
        trial_coop::Reset();ReleaseAll();test_open=true;
    };
    const auto arm=[](){trial_controls::BeginCapture(0);Poll(0);};
    const auto key=[](unsigned source,LPARAM bits=0,UINT down=WM_KEYDOWN,UINT up=WM_KEYUP){
        ControlsCaptureMessage(down,source,bits);
        ControlsCaptureMessage(up,source,bits);
    };
    // Issue 26: both events arrive between guest polls. GetAsyncKeyState sees
    // no held J at either poll; the window-delivered press must survive.
    reset();arm();key('J');assert(Neutral(Poll(0)));
    assert(trial_controls::TakeCapture()=='J'&&!trial_controls::CaptureWaiting());
    assert(!trial_controls::TakeCapture());
    // A row activated on click-release begins with neutral physical input.
    // A fresh key need not wait for a guest poll or a UI TakeCapture call.
    reset();trial_controls::BeginCapture(0);key('J');
    assert(trial_controls::TakeCapture()=='J'&&!trial_controls::CaptureWaiting());

    // Releasing the opening mouse/keyboard press can arm the next press even
    // when the guest has not polled again. The opener itself is never bound.
    for(unsigned opener:{unsigned(VK_LBUTTON),unsigned(VK_RETURN)}){
        reset();physical_keys[opener]=true;trial_controls::BeginCapture(0);Poll(0);
        const UINT down=opener==VK_LBUTTON?WM_LBUTTONDOWN:WM_KEYDOWN;
        const UINT up=opener==VK_LBUTTON?WM_LBUTTONUP:WM_KEYUP;
        ControlsCaptureMessage(down,opener==VK_LBUTTON?0:opener);
        assert(!trial_controls::TakeCapture()&&trial_controls::CaptureWaiting());
        physical_keys[opener]=false;ControlsCaptureMessage(up,opener==VK_LBUTTON?0:opener);
        key('J');assert(trial_controls::TakeCapture()=='J');
    }
    // Releasing one opening input does not ignore another held key or pad.
    reset();physical_keys[VK_LBUTTON]=physical_keys['K']=true;
    trial_controls::BeginCapture(0);Poll(0);
    physical_keys[VK_LBUTTON]=false;ControlsCaptureMessage(WM_LBUTTONUP,0);
    key('J');assert(!trial_controls::TakeCapture()&&trial_controls::CaptureWaiting());
    physical_keys['K']=false;ControlsCaptureMessage(WM_KEYUP,'K');
    key('I');assert(trial_controls::TakeCapture()=='I');
    reset();Poll(0,Controller(2));trial_controls::BeginCapture(0);
    key('J');assert(!trial_controls::TakeCapture());
    input::Pad idle;idle.connected=true;Poll(0,idle);key('I');
    assert(trial_controls::TakeCapture()=='I');

    struct MousePress{UINT down,up;WPARAM parameter;unsigned source;};
    const MousePress mouse[]={
        {WM_LBUTTONDOWN,WM_LBUTTONUP,0,VK_LBUTTON},
        {WM_RBUTTONDOWN,WM_RBUTTONUP,0,VK_RBUTTON},
        {WM_MBUTTONDOWN,WM_MBUTTONUP,0,VK_MBUTTON},
        {WM_XBUTTONDOWN,WM_XBUTTONUP,MAKEWPARAM(0,XBUTTON1),VK_XBUTTON1},
        {WM_XBUTTONDOWN,WM_XBUTTONUP,MAKEWPARAM(0,XBUTTON2),VK_XBUTTON2}};
    for(const auto& press:mouse){
        reset();arm();ControlsCaptureMessage(press.down,press.parameter);
        ControlsCaptureMessage(press.up,press.parameter);Poll(0);
        assert(trial_controls::TakeCapture()==press.source&&!trial_controls::TakeCapture());
    }
    reset();arm();key('J',LPARAM(1ull<<30));
    assert(!trial_controls::TakeCapture()&&trial_controls::CaptureWaiting());
    key('J');assert(trial_controls::TakeCapture()=='J');
    key('J',LPARAM(1ull<<30));assert(!trial_controls::TakeCapture());

    struct Modifier{unsigned key,scan,extended,source;bool system;};
    const Modifier modifiers[]={
        {VK_SHIFT,0x2A,0,VK_LSHIFT,false},{VK_SHIFT,0x36,0,VK_RSHIFT,false},
        {VK_CONTROL,0x1D,0,VK_LCONTROL,false},{VK_CONTROL,0x1D,1,VK_RCONTROL,false},
        {VK_MENU,0x38,0,VK_LMENU,true},{VK_MENU,0x38,1,VK_RMENU,true}};
    for(const auto& modifier:modifiers){
        reset();arm();const LPARAM bits=LPARAM(modifier.scan<<16)|(LPARAM(modifier.extended)<<24);
        key(modifier.key,bits,modifier.system?WM_SYSKEYDOWN:WM_KEYDOWN,modifier.system?WM_SYSKEYUP:WM_KEYUP);
        Poll(0);assert(trial_controls::TakeCapture()==modifier.source);
    }

    for(UINT loss:{UINT(WM_KILLFOCUS),UINT(WM_ACTIVATEAPP)}){
        reset();arm();key('J');test_focused=false;ControlsCaptureMessage(loss,0);
        assert(!trial_controls::TakeCapture()&&!trial_controls::CaptureWaiting());
        ControlsCaptureMessage(WM_KEYUP,'J');test_focused=true;arm();
        assert(!trial_controls::TakeCapture());key('K');assert(trial_controls::TakeCapture()=='K');
        reset();arm();test_focused=false;key('J');
        assert(!trial_controls::TakeCapture());test_focused=true;
    }
    reset();arm();ControlsCaptureMessage(WM_KEYDOWN,VK_ESCAPE);
    ControlsCaptureMessage(WM_KEYUP,VK_ESCAPE);
    assert(!trial_controls::CaptureWaiting()&&!trial_controls::TakeCapture());

    // Physical keyboard messages belong only to P1. P2 still captures the
    // controller on its own logical port, or port zero before co-op starts.
    for(bool coop:{false,true}){
        reset();trial_coop::SetActive(coop);
        trial_controls::BeginCapture(0,0);trial_controls::BeginCapture(1,1);
        Poll(0,idle);if(coop)Poll(1,idle);
        key('J');ControlsCaptureMessage(WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA));
        assert(trial_controls::TakeCapture(0)=='J');
        assert(!trial_controls::TakeCapture(1)&&trial_controls::CaptureWaiting(1));
        Poll(coop?1:0,Controller(3));assert(trial_controls::TakeCapture(1)==8);
    }
    reset();trial_controls::CancelCapture(0);trial_controls::CancelCapture(1);ReleaseAll();
    std::puts("controls capture: between-poll key/mouse events, opener release, repeats, modifiers, focus and P2 isolation passed");
}
static void CheckRagdollDragInput(){
    trial_coop::SetActive(true);trial_coop::ResetPauseOwner();
    menu_mode=false;gameplay=true;captured=true;test_presentation=0;intro_gate={};
    trial_controls::CancelCapture(0);trial_controls::CancelCapture(1);ReleaseAll();
    input::Pad pad;pad.connected=true;
    auto poll=[&](){Poll(0);Poll(1,pad);};
    poll();assert(drag_allowed[0]&&drag_allowed[1]);
    // Menu/capture cancellation must publish even when no guest poll runs.
    ucrr_host_menu_mode(1);assert(!drag_allowed[0]&&!drag_allowed[1]);
    ucrr_host_menu_mode(0);poll();assert(drag_allowed[0]&&drag_allowed[1]);
    for(unsigned slot=0;slot<2;++slot){
        trial_controls::BeginCapture(slot?1:0,slot);assert(!drag_allowed[slot]&&drag_allowed[1-slot]);
        poll();assert(!drag_allowed[slot]);trial_controls::CancelCapture(slot);poll();
    }
    for(unsigned reason=0;reason<4;++reason){
        if(reason==0)test_focused=false;
        if(reason==1)test_open=true;
        if(reason==2)test_presentation=2;
        if(reason==3)intro_gate.Context(99,0,true,true);
        poll();assert(!drag_allowed[0]&&!drag_allowed[1]);
        test_focused=true;test_open=false;test_presentation=0;intro_gate={};
        poll();assert(drag_allowed[0]&&drag_allowed[1]);
    }
    TrialGraphicsInputChanged();assert(!drag_allowed[0]&&!drag_allowed[1]);poll();
    for(unsigned owner=0;owner<2;++owner){
        trial_coop::pause_state.Sample(false,false);
        trial_coop::pause_state.Sample(owner==0,owner==1);
        trial_coop::pause_state.Consume(true);trial_coop::pause_state.Enter();
        poll();assert(!drag_allowed[1-owner]);
        trial_coop::ResetPauseOwner();poll();assert(drag_allowed[0]&&drag_allowed[1]);
    }
    unsigned cancelled=drag_cancellations[1];Poll(1);
    assert(!drag_allowed[1]&&drag_cancellations[1]==cancelled+1);
    Poll(1,pad);assert(drag_allowed[1]);
    Poll(0,pad);cancelled=drag_cancellations[0];Poll(0);
    assert(drag_allowed[0]&&drag_cancellations[0]==cancelled+1); // Keyboard remains usable after unplug.
    Poll(0);assert(drag_cancellations[0]==cancelled+1);
    Poll(2,pad);Poll(3,pad);assert(drag_allowed[0]&&drag_allowed[1]);
    gameplay=false;poll();assert(!drag_allowed[0]&&!drag_allowed[1]);gameplay=true;
    trial_coop::Reset();ReleaseAll();assert(drag_allowed[0]&&!drag_allowed[1]);
}
static void CheckWeaponWheelInput(){
    trial_coop::Reset();ReleaseAll();menu_mode=false;gameplay=true;captured=true;intro_gate={};
    keyboard_defaults(&keyboard_config);controller_defaults(&controller_config);controller_publish();
    for(unsigned p=0;p<2;++p){
        trial_controls::wheel_loaded[p]=true;
        std::memset(trial_controls::wheel_binding[p],0,sizeof trial_controls::wheel_binding[p]);
        std::memset(trial_controls::melee_wheel_binding[p],0,sizeof trial_controls::melee_wheel_binding[p]);
    }
    trial_controls::wheel_binding[0][0][0]=VK_TAB;
    physical_keys[VK_TAB]=true;Poll(0);
    assert(wheel_inputs[0].down&&wheel_inputs[0].allowed&&wheel_inputs[0].keyboard&&wheel_inputs[0].kind==trial_weapon_wheel::Kind::Guns);
    test_wheel_blocked[0]=true;
    for(int key:{int('W'),int('R'),int('F'),int('C'),VK_LBUTTON,VK_RBUTTON,VK_MBUTTON})physical_keys[key]=true;
    dx=12;dy=24;spin_dx=17;spin_dy=19;order_phase=2;order_buttons=1;order_held=true;
    auto p=Poll(0);assert(p.ly==32767&&!p.rx&&!p.ry&&!p.buttons);
    for(auto v:p.analog)assert(!v);
    assert(!health_allowed[0]&&!aim_allowed[0]&&!drag_allowed[0]);
    assert(!dx&&!dy&&!spin_dx&&!spin_dy&&!order_phase&&!order_buttons&&!order_held);
    const auto publication=wheel_publications[0];TrialInputPublish();
    assert(!reload_enabled&&!conversation_enabled&&wheel_publications[0]==publication+1);
    RAWINPUT raw{};raw.header.dwType=RIM_TYPEMOUSE;raw.data.mouse.lLastX=80;raw.data.mouse.lLastY=-25;
    test_wheel_mouse=true;TestMouseMessage(WM_INPUT,reinterpret_cast<intptr_t>(&raw));
    assert(wheel_mouse_x==80&&wheel_mouse_y==-25&&!dx&&!dy);
    physical_keys[VK_ESCAPE]=true;p=Poll(0);assert(p.buttons&16);physical_keys[VK_ESCAPE]=false;
    // Closing must keep held attacks/reload out until their real release, without blocking movement.
    test_wheel_blocked[0]=false;physical_keys[VK_TAB]=false;test_wheel_mouse=false;
    p=Poll(0);for(auto v:p.analog)assert(!v);assert(p.ly==32767);
    p=Poll(0);TrialInputPublish();for(auto v:p.analog)assert(!v);
    assert(!reload_down&&!conversation_down&&p.ly==32767);
    ReleaseAll();captured=true;physical_keys[VK_LBUTTON]=true;p=Poll(0);assert(p.analog[7]==255);
    // P2 selects with its physical right stick; P1 input and movement remain independent.
    ReleaseAll();trial_coop::SetActive(true);trial_controls::LoadSecond();
    controller_defaults(&trial_controls::second_controller);
    trial_controls::wheel_binding[1][1][0]=12;
    input::Pad pad;pad.connected=true;pad.buttons=128;pad.analog[7]=255;
    pad.lx=22000;pad.ly=18000;pad.rx=-25000;pad.ry=20000;
    test_wheel_blocked[1]=true;p=Poll(1,pad);
    assert(wheel_inputs[1].down&&wheel_inputs[1].allowed&&!wheel_inputs[1].keyboard);
    assert(wheel_inputs[1].x<-.7f&&wheel_inputs[1].y<-.6f);
    assert(p.lx==pad.lx&&p.ly==pad.ly&&!p.rx&&!p.ry&&!p.analog[7]&&!p.buttons);
    physical_keys[VK_LBUTTON]=true;assert(Poll(0).analog[7]==255);
    test_wheel_blocked[1]=false;pad.buttons=0;Poll(1,pad);p=Poll(1,pad);assert(!p.analog[7]);
    pad.analog[7]=0;Poll(1,pad);pad.analog[7]=255;assert(Poll(1,pad).analog[7]==255);
    for(unsigned reason=0;reason<5;++reason){
        ReleaseAll();captured=true;test_wheel_blocked[0]=test_wheel_blocked[1]=true;
        if(reason==0)test_focused=false;
        if(reason==1)test_open=true;
        if(reason==2)test_presentation=2;
        if(reason==3)ucrr_host_menu_mode(1);
        if(reason==4)TrialIntroMovie(99,0,true,true);
        Poll(0);Poll(1,pad);assert(!test_wheel_blocked[0]&&!test_wheel_blocked[1]);
        test_focused=true;test_open=false;test_presentation=0;ucrr_host_menu_mode(0);TrialIntroMovie(0,0,false,false);
    }
    test_wheel_blocked[1]=true;Poll(1);assert(!test_wheel_blocked[1]);
    // Disconnecting a selecting controller cancels, never acts as a release-to-select.
    ReleaseAll();captured=true;trial_controls::wheel_binding[0][1][0]=12;
    pad.buttons=128;Poll(0,pad);test_wheel_blocked[0]=true;Poll(0);
    assert(!test_wheel_blocked[0]);
    physical_keys[VK_TAB]=true;Poll(0,pad);test_wheel_blocked[0]=true;Poll(0);
    assert(test_wheel_blocked[0]);trial_weapon_wheel::Cancel(0);
    ReleaseAll();captured=true;
    auto saved_controller=trial_controls::second_controller;
    trial_controls::second_controller.binding[7][0]=22;
    pad={};pad.connected=true;pad.rx=25000;test_wheel_blocked[1]=true;Poll(1,pad);
    test_wheel_blocked[1]=false;Poll(1,pad);assert(!Poll(1,pad).analog[7]);
    pad.rx=0;Poll(1,pad);pad.rx=25000;assert(Poll(1,pad).analog[7]>30);
    trial_controls::second_controller=saved_controller;
    // Explicit Allow Shared keeps movement active and resumes its shared action after closing.
    trial_coop::Reset();ReleaseAll();captured=true;
    auto saved_keyboard=keyboard_config;keyboard_config.binding[7][0]='W';
    physical_keys['W']=true;test_wheel_blocked[0]=true;p=Poll(0);
    assert(p.ly==32767&&!p.analog[7]);test_wheel_blocked[0]=false;
    p=Poll(0);assert(p.ly==32767&&!p.analog[7]);p=Poll(0);assert(p.ly==32767&&p.analog[7]==255);
    keyboard_config=saved_keyboard;
    // Each action selects its own group. Overlap or a sampled source handoff
    // cancels the old selection and requires all wheel inputs to be released.
    trial_coop::Reset();ReleaseAll();captured=true;
    trial_controls::melee_wheel_binding[0][0][0]='G';
    physical_keys['G']=true;Poll(0);test_wheel_blocked[0]=true;
    assert(wheel_inputs[0].allowed&&wheel_inputs[0].keyboard&&wheel_inputs[0].kind==trial_weapon_wheel::Kind::MeleeThrowables);
    physical_keys[VK_TAB]=true;Poll(0);assert(!wheel_inputs[0].allowed&&!test_wheel_blocked[0]);
    physical_keys[VK_TAB]=false;Poll(0);assert(!wheel_inputs[0].allowed);
    physical_keys['G']=false;Poll(0);physical_keys['G']=true;Poll(0);
    assert(wheel_inputs[0].allowed&&wheel_inputs[0].kind==trial_weapon_wheel::Kind::MeleeThrowables);
    test_wheel_blocked[0]=true;physical_keys['G']=false;physical_keys[VK_TAB]=true;Poll(0);
    assert(!wheel_inputs[0].allowed&&!test_wheel_blocked[0]);
    ReleaseAll();captured=true;physical_keys[VK_TAB]=true;Poll(0);
    assert(wheel_inputs[0].allowed&&wheel_inputs[0].kind==trial_weapon_wheel::Kind::Guns);
    ReleaseAll();captured=true;
    trial_controls::melee_wheel_binding[0][1][0]=12;
    pad={};pad.connected=true;pad.buttons=128;
    trial_controls::wheel_binding[0][1][0]=0;
    physical_keys['G']=true;Poll(0,pad);test_wheel_blocked[0]=true;
    assert(wheel_inputs[0].allowed&&wheel_inputs[0].keyboard);
    physical_keys['G']=false;Poll(0,pad);
    assert(!wheel_inputs[0].allowed&&!test_wheel_blocked[0]);
    pad.buttons=0;Poll(0,pad);pad.buttons=128;Poll(0,pad);
    assert(wheel_inputs[0].allowed&&!wheel_inputs[0].keyboard&&wheel_inputs[0].kind==trial_weapon_wheel::Kind::MeleeThrowables);
    test_wheel_blocked[0]=true;Poll(0);assert(!test_wheel_blocked[0]);
    // Co-op players can hold different groups independently.
    ReleaseAll();captured=true;trial_coop::SetActive(true);
    trial_controls::wheel_binding[1][1][0]=0;
    trial_controls::melee_wheel_binding[1][1][0]=12;
    physical_keys[VK_TAB]=true;Poll(0);pad.buttons=128;Poll(1,pad);
    assert(wheel_inputs[0].allowed&&wheel_inputs[0].kind==trial_weapon_wheel::Kind::Guns);
    assert(wheel_inputs[1].allowed&&wheel_inputs[1].kind==trial_weapon_wheel::Kind::MeleeThrowables&&!wheel_inputs[1].keyboard);
    physical_keys[VK_TAB]=false;Poll(0);Poll(1,pad);assert(wheel_inputs[1].down&&wheel_inputs[1].allowed);
    for(unsigned player=0;player<2;++player)std::memset(trial_controls::melee_wheel_binding[player],0,sizeof trial_controls::melee_wheel_binding[player]);
    trial_coop::Reset();ReleaseAll();
    std::puts("weapon wheel adapter: separate groups, source ownership, overlap cancellation, per-player selection, mouse routing and held-action release passed");
}
static void CheckMouseLook(){
    constexpr uint32_t first=0x10000,second=0x11000;
    RAWINPUT raw{};raw.header.dwType=RIM_TYPEMOUSE;
    raw.data.mouse.lLastX=100;raw.data.mouse.lLastY=50;
    for(bool coop:{false,true})for(unsigned invert:{0u,1u})for(double scale:{.01,.5,1.0,2.0}){
        zoom_scale=scale;
        ReleaseAll();trial_coop::Reset();trial_coop::SetActive(coop);
        std::memset(mouse_guest,0,sizeof mouse_guest);
        MEM32(second+0x368)=1;
        MEMF(first+0x37c)=MEMF(second+0x37c)=1.5f;
        MEMF(first+0x690)=.7f;
        captured=true;gameplay=true;menu_mode=false;order_held=false;
        dx=dy=spin_dx=spin_dy=order_x=order_y=0;mouse_sensitivity=400;mouse_invert=invert;
        TestMouseMessage(WM_INPUT,reinterpret_cast<intptr_t>(&raw));
        assert(dx==100&&dy==50&&spin_dx==100&&spin_dy==50);
        TestGuestMouse(second);assert(dx==100&&dy==50); // P2 cannot consume P1's mouse.
        assert(MEMF(second+0x688)==0&&MEMF(second+0x68c)==0);
        TestGuestMouse(first);
        assert(std::fabs(MEMF(first+0x688)-(invert?.05f:-.05f)*scale)<.000001f);
        assert(std::fabs(MEMF(first+0x68c)+.1f*scale)<.000001f&&MEMF(first+0x690)==.7f);
        assert(!dx&&!dy&&spin_dx==100&&spin_dy==50); // Spin keeps physical direction.
        const float pitch=MEMF(first+0x688),yaw=MEMF(first+0x68c);
        TestGuestMouse(first);assert(MEMF(first+0x688)==pitch&&MEMF(first+0x68c)==yaw);
        input::Pad pad;pad.connected=true;pad.rx=17000;pad.ry=-21000;
        const auto actual=Poll(coop?1:0,pad);assert(actual.rx==pad.rx&&actual.ry==pad.ry);
        InterlockedExchange(&keyboard_mode,0);dx=100;dy=50;TestGuestMouse(first);
        assert(dx==100&&dy==50&&MEMF(first+0x688)==pitch); // Controller look is untouched.
        xbox_KeyboardNoteInput();test_focused=false;TestGuestMouse(first);
        assert(dx==100&&dy==50&&MEMF(first+0x688)==pitch);test_focused=true;
        dx=dy=0;spin_dx=spin_dy=0;order_held=true;
        TestMouseMessage(WM_INPUT,reinterpret_cast<intptr_t>(&raw));
        assert(!dx&&!dy&&!spin_dx&&!spin_dy&&order_x==100&&order_y==50&&OrderDirection()==8);
        order_x=order_y=0;raw.data.mouse.lLastX=0;raw.data.mouse.lLastY=-80;
        TestMouseMessage(WM_INPUT,reinterpret_cast<intptr_t>(&raw));
        assert(order_y==-80&&OrderDirection()==1); // Up remains Up in the order gesture.
        order_held=false;raw.data.mouse.lLastX=100;raw.data.mouse.lLastY=50;
        captured=false;TestMouseMessage(WM_INPUT,reinterpret_cast<intptr_t>(&raw));assert(!dx&&!dy);
    }
    zoom_scale=1;mouse_invert=0;trial_coop::Reset();order_held=false;order_x=order_y=spin_dx=spin_dy=0;ReleaseAll();
    gameplay=false;menu_mode=true;captured=false;
}
static void CheckManualDevices(){
    using namespace trial_controls;
    constexpr uint32_t first=0x10000,second=0x11000;
    trial_coop::Reset();trial_coop::ResetPauseOwner();ReleaseAll();
    gameplay=captured=true;menu_mode=false;intro_gate={};test_presentation=1;
    keyboard_defaults(&keyboard_config);controller_defaults(&controller_config);
    controller_config.stick_deadzone[1]=0;controller_publish();
    health_binding[0][0][0]='H';scope_zoom[0][0][0]='N';wheel_binding[0][0][0]=VK_TAB;
    health_loaded[0]=aim_loaded[0]=wheel_loaded[0]=true;
    zoom_sensitivity[0]=75;zoom_sensitivity[1]=120;aim_loaded[1]=true;
    const auto start=[](trial_coop::Layout devices){
        trial_coop::Reset();trial_coop::ResetPauseOwner();ReleaseAll();
        assert(trial_coop::Request(trial_coop::Character::TZero,trial_coop::Character::Avenger,devices));
        trial_coop::SetActive(true);TrialGraphicsInputChanged();ReleaseAll();
    };
    for(int port:{0,1}){
        start({port,-1});
        assert(!Poll(0).connected&&Poll(1).connected&&ZoomSensitivity(1)==75);
        auto pad=Controller(4);pad.rx=21200;pad.analog[6]=147;
        for(int key:{int('W'),int('F'),int('R'),int('N'),int('H'),VK_LBUTTON,VK_RBUTTON})physical_keys[key]=true;
        xbox_KeyboardConsumeMouseClick(0);TrialInputPublish();
        assert(conversation_down&&conversation_enabled&&reload_down&&reload_enabled);
        const auto a=Poll(0,pad);RegisterControllerAxes(0x20000);
        const auto b=Poll(1);
        assert(a.lx==30000&&!a.ly&&a.rx==21200&&!a.analog[0]&&!a.analog[7]&&a.analog[6]==147);
        assert(!b.lx&&b.ly==32767&&!b.rx&&b.analog[0]==255&&b.analog[7]==255&&(b.buttons&128));
        assert(!aim_cycle[0]&&aim_cycle[1]&&!health_down[0]&&health_down[1]&&drag_allowed[1]);
        float response=0;assert(NativeControllerResponse(0x20008,.4f,1.f/.45f,response)&&response>0);
        ReleaseAll();dx=dy=spin_dx=spin_dy=0;order_held=false;
        std::memset(mouse_guest,0,sizeof mouse_guest);
        MEM32(second+0x368)=1;MEMF(first+0x37c)=MEMF(second+0x37c)=1.5f;
        RAWINPUT raw{};raw.header.dwType=RIM_TYPEMOUSE;
        raw.data.mouse.lLastX=100;raw.data.mouse.lLastY=50;
        mouse_invert=0;mouse_sensitivity=400;zoom_scale=1;
        TestMouseMessage(WM_INPUT,reinterpret_cast<intptr_t>(&raw));
        Poll(0,pad);TestGuestMouse(first);
        assert(dx==100&&dy==50&&!MEMF(first+0x688)&&!MEMF(first+0x68c));
        TestGuestMouse(second);
        assert(!dx&&!dy&&std::abs(MEMF(second+0x688)+.05f)<.000001f&&std::abs(MEMF(second+0x68c)+.1f)<.000001f);
        // A mouse press carried through the end of a movie belongs to P2.
        // P1 can still move while P2 releases the skip button.
        TrialIntroMovie(77,5,true,true);physical_keys[VK_LBUTTON]=true;
        Poll(0);intro_gate.Close(77);assert(intro_gate.consumed[5]);
        assert(Poll(0,pad).lx==30000&&Neutral(Poll(1)));
        ReleaseAll();physical_keys[VK_LBUTTON]=true;assert(Poll(1).analog[7]==255);ReleaseAll();
        physical_keys[VK_TAB]=true;Poll(0,pad);Poll(1);
        assert(!wheel_inputs[0].down&&wheel_inputs[1].down&&wheel_inputs[1].keyboard&&wheel_inputs[1].allowed);
        ReleaseAll();
        // P1 controller activity cannot consume the second player's quick tap.
        menu_key_taps.Event('W',true,false,true);menu_key_taps.Event('W',false,false,true);
        TrialMenuKeysBegin();assert(!Poll(0,pad).ly);assert(Poll(1).ly==32767);TrialMenuKeysEnd();
        TrialMenuKeysBegin();assert(!Poll(1).ly);TrialMenuKeysEnd();
        test_presentation=2;physical_keys['W']=physical_keys[VK_LBUTTON]=physical_keys[VK_ESCAPE]=true;
        assert(Neutral(Poll(0)));auto cinematic=Poll(1);assert(cinematic.buttons==16&&!cinematic.ly&&!cinematic.analog[7]);
        test_presentation=1;ReleaseAll();
        physical_keys[VK_ESCAPE]=true;assert(!(Poll(0,pad).buttons&16)&&(Poll(1).buttons&16));ReleaseAll();
        trial_coop::pause_state.Sample(false,false);trial_coop::pause_state.Sample(false,true);
        trial_coop::pause_state.Consume(true);trial_coop::pause_state.Enter();menu_mode=true;ReleaseAll();
        assert(xbox_KeyboardMode()&&!trial_coop::PauseBlocksKeyboard());
        physical_keys[VK_RETURN]=true;
        assert(Neutral(Poll(0,pad))&&Poll(1).analog[0]==255&&menu_pad_port==1);
        ReleaseAll();test_open=true;Poll(0,pad);BeginCapture(0);
        ControlsCaptureMessage(WM_KEYDOWN,'Q');ControlsCaptureMessage(WM_KEYUP,'Q');
        assert(TakeCapture()=='Q');
        trial_coop::ResetPauseOwner();menu_mode=false;ReleaseAll();
    }
    // When both pads are selected the keyboard must never contribute gameplay.
    start({1,0});
    for(int key:{int('W'),int('F'),int('R'),int('H'),VK_LBUTTON,VK_RBUTTON,VK_ESCAPE})physical_keys[key]=true;
    input::Pad pad;pad.connected=true;TrialInputPublish();
    assert(Neutral(Poll(0,pad))&&Neutral(Poll(1,pad))&&!TrialMouseActive());
    assert(!conversation_enabled&&!reload_enabled&&!health_down[0]&&!health_down[1]);
    trial_coop::Reset();ReleaseAll();
    std::puts("Manual co-op devices: P2 keyboard and mouse, P1 stick, pause, capture, gestures, taps and dual-pad isolation passed");
}
#undef MEM32
#undef MEMF
static void CheckNativeMenuY(){
    // The UI observes Y for qualified pause shortcuts. With no native panel
    // open, the original main-menu code recognizer must receive the same Y.
    trial_coop::Reset();ReleaseAll();gameplay=false;menu_mode=true;captured=false;
    InterlockedExchange(&keyboard_mode,0);
    input::Pad raw;raw.connected=true;
    coop_menu_open=true;test_open=true;
    for(unsigned port=0;port<2;++port)for(unsigned pressure:{0u,30u,31u,255u}){
        raw.analog[2]=uint8_t(pressure);const auto calls=menu_pad_calls;
        assert(Neutral(Poll(port,raw))&&menu_pad_calls==calls+1&&menu_pad_port==port);
        assert(bool(menu_pad_buttons&0x100)==(pressure>30));
    }
    coop_menu_open=test_open=false;raw.analog[2]=0;
    for(unsigned pressure:{0u,30u,171u,255u}){
        raw.analog[3]=uint8_t(pressure);
        const auto calls=menu_pad_calls;
        const auto actual=Poll(0,raw);
        assert(menu_pad_calls==calls+1&&menu_pad_connected);
        assert(bool(menu_pad_buttons&0x200)==(pressure>30));
        assert(actual.connected&&actual.buttons==raw.buttons);
        assert(!std::memcmp(actual.analog,raw.analog,sizeof raw.analog));
    }
    // A real host panel owns input, and its closing Y cannot leak into the
    // native code sequence until released. A fresh Y resumes unchanged.
    test_open=true;TrialGraphicsInputChanged();assert(Neutral(Poll(0,raw)));
    Close();assert(Neutral(Poll(0,raw)));assert(Neutral(Poll(0,raw)));
    assert(Neutral(Poll(0)));assert(Poll(0,raw).analog[3]==255);
    ReleaseAll();xbox_KeyboardNoteInput();
}
static void CheckPlayerActions(){
    trial_coop::Reset();trial_coop::SetActive(true);ReleaseAll();
    gameplay=true;menu_mode=false;captured=true;
    for(unsigned slot=0;slot<2;++slot){
        trial_controls::LoadActions(slot);
        trial_controls::walk_mode[slot]=1;
        trial_controls::walk_binding[slot][slot?1:0][0]=slot?1:'J';
        trial_controls::hud_binding[slot][slot?1:0][0]=slot?2:'K';
        trial_player_actions::Reset(slot);
    }
    input::Pad pad;pad.connected=true;
    Poll(0);Poll(1,pad);
    physical_keys['J']=true;physical_keys['K']=true;Poll(0);Poll(1,pad);
    assert(trial_player_actions::MovementScale(0)==.35f&&!trial_player_actions::HudVisible(0));
    assert(trial_player_actions::MovementScale(1)==1&&trial_player_actions::HudVisible(1));
    physical_keys['J']=physical_keys['K']=false;Poll(0);
    pad.analog[0]=pad.analog[1]=255;Poll(1,pad);
    assert(trial_player_actions::MovementScale(1)==.35f&&!trial_player_actions::HudVisible(1));
    test_open=true;Poll(0);Poll(1,pad);
    assert(trial_player_actions::MovementScale(0)==1&&trial_player_actions::MovementScale(1)==1);
    test_open=false;Poll(1,pad);assert(trial_player_actions::MovementScale(1)==1);
    pad.analog[0]=pad.analog[1]=0;Poll(1,pad);
    pad.analog[0]=255;Poll(1,pad);assert(trial_player_actions::MovementScale(1)==.35f);
    trial_player_actions::Reset(1);Poll(1,pad);
    assert(trial_player_actions::MovementScale(1)==1&&trial_player_actions::HudVisible(1));
    for(unsigned slot=0;slot<2;++slot){
        trial_player_actions::Reset(slot);
        std::memset(trial_controls::walk_binding[slot],0,sizeof trial_controls::walk_binding[slot]);
        std::memset(trial_controls::hud_binding[slot],0,sizeof trial_controls::hud_binding[slot]);
        trial_controls::walk_mode[slot]=0;
    }
    trial_coop::Reset();ReleaseAll();
}
static void HealthGestures(){
    using Use=TrialHealthPackUse;
    for(unsigned player=0;player<2;++player){
        trial_coop::Reset();trial_coop::SetActive(true);ReleaseAll();
        captured=true;menu_mode=false;gameplay=true;test_presentation=1;
        health_requests[0]=health_requests[1]=0;health_gesture[player].Reset();
        test_health_status[player]={1,3,true,false};
        auto poll=[&](bool down,unsigned elapsed=0){
            test_ticks+=elapsed;input::Pad p{};p.connected=true;p.buttons=down?2:0;return Poll(player,p);
        };
        poll(false);poll(true);poll(false,80);poll(true,150);
        assert(health_requests[player]==1&&requested_health[player]==Use::Self&&!health_requests[1-player]);
        poll(true,1000);assert(health_requests[player]==1);poll(false);
        // A hold is admitted only for an aimed partner; one use per release.
        test_health_status[player].can_revive=true;poll(true,500);
        assert(!(poll(true,649).buttons&2)&&health_requests[player]==1);
        poll(true,1);assert(health_requests[player]==2&&requested_health[player]==Use::Partner);
        poll(true,1000);assert(health_requests[player]==2);poll(false);
        poll(true,500);test_health_status[player].can_revive=false;poll(true,800);
        assert(health_requests[player]==2);poll(false);poll(true,500);poll(true,700);
        assert(health_requests[player]==2);poll(false); // ordinary held orders never heal
        // A menu/focus/cinematic/disconnect transition cannot complete a stale hold or double tap.
        for(unsigned reason=0;reason<6;++reason){
            test_health_status[player].can_revive=true;poll(true,500);
            if(reason==0)test_open=true;if(reason==1)menu_mode=true;if(reason==2)test_focused=false;
            if(reason==3)test_presentation=2;if(reason==4)TrialGraphicsInputChanged();
            if(reason==5){input::Pad p{};p.buttons=2;Poll(player,p);}else poll(true,800);
            test_open=false;menu_mode=false;test_focused=true;test_presentation=1;
            poll(true,800);assert(health_requests[player]==2);poll(false);
        }
        // X retains its normal gameplay action; only ImGui window switching is removed.
        input::Pad x{};x.connected=true;x.analog[2]=255;assert(Poll(player,x).analog[2]==255);
        test_health_status[player].can_revive=false;test_health_status[player].can_heal_partner=true;
        poll(false);poll(true,500);poll(true,650);
        assert(health_requests[player]==3&&requested_health[player]==Use::Partner&&!health_requests[1-player]);poll(false);
        trial_health::enabled=false;
        poll(true,500);assert(poll(true,800).buttons&2);poll(false);poll(true,100);poll(false,80);poll(true,150);
        assert(health_requests[player]==3&&!health_allowed[player]);
        trial_health::enabled=true;poll(false);
    }
    test_health_status[0]=test_health_status[1]={};trial_coop::Reset();ReleaseAll();
    trial_coop::SetActive(true);captured=true;menu_mode=false;gameplay=true;test_presentation=1;
    trial_controls::partner_loaded=true;trial_controls::partner_binding[0]='J';trial_controls::partner_binding[1]=0;
    partner_key_held=false;health_requests[0]=health_requests[1]=0;
    physical_keys['J']=true;Poll(1);assert(!health_requests[0]&&!health_requests[1]);
    Poll(0);assert(health_requests[0]==1&&requested_health[0]==Use::Partner&&!health_requests[1]);
    Poll(0);assert(health_requests[0]==1);physical_keys['J']=false;Poll(0);
    menu_mode=true;physical_keys['J']=true;Poll(0);menu_mode=false;Poll(0);assert(health_requests[0]==1);
    physical_keys['J']=false;Poll(0);physical_keys['J']=true;Poll(0);assert(health_requests[0]==2);
    trial_coop::Reset();ReleaseAll();
    puts("Health gestures: both pad owners, timing, one-shot use, cancelled partner, menus/focus/cinematics/disconnect and unchanged X passed");
}
static void CheckControllerDeadzones(){
    using namespace trial_controls;
    trial_coop::SetActive(true);trial_coop::ResetPauseOwner();
    menu_mode=false;gameplay=true;captured=true;test_presentation=0;intro_gate={};
    CancelCapture(0);CancelCapture(1);ReleaseAll();
    keyboard_defaults(&keyboard_config);
    controller_defaults(&controller_config);controller_defaults(&second_controller);second_loaded=true;
    controller_config.deadzone[0]=20; // An upgraded profile must not stack this at 0%.
    controller_config.stick_deadzone[0]=0;controller_config.stick_deadzone[1]=30;
    second_controller.stick_deadzone[0]=20;second_controller.stick_deadzone[1]=0;controller_publish();
    InterlockedExchange(&keyboard_mode,0);
    input::Pad pad;pad.connected=true;pad.lx=pad.ly=pad.rx=pad.ry=1000;
    auto poll=[&](unsigned player){auto result=Poll(int(player),pad);RegisterControllerAxes(player?0x20000:0x10000);return result;};
    auto response=[&](uint32_t source,float& value){return NativeControllerResponse(source,.4f,1.f/(.85f-.4f),value);};
    assert(poll(0).lx==0);poll(1);
    float value=0;
    assert(response(0x10000,value)&&value>.03f);assert(response(0x10008,value)&&value==0);
    assert(response(0x20000,value)&&value==0);assert(response(0x20008,value)&&value>.03f);
    assert(!response(0x10001,value)&&!response(0x30000,value));
    // Keyboard ownership also excludes drift from unused axes and the other stick.
    physical_keys['W']=true;poll(0);
    for(unsigned axis=0;axis<4;++axis)assert(!response(0x10000+4*axis,value));
    assert(response(0x20008,value)&&value>.03f);
    physical_keys['W']=false;poll(0);assert(!response(0x10004,value));
    pad.buttons=1;poll(0);pad.buttons=0;assert(response(0x10004,value));
    ucrr_host_menu_mode(1);assert(!response(0x10000,value)&&!response(0x20008,value));
    poll(0);assert(!response(0x10000,value));ucrr_host_menu_mode(0);
    ReleaseAll();poll(0);poll(1);assert(response(0x10000,value));
    BeginCapture(1,0);assert(!response(0x10000,value)&&response(0x20008,value));poll(0);assert(!response(0x10000,value));CancelCapture(0);
    ReleaseAll();poll(0);poll(1);BeginCapture(1,1);assert(!response(0x20008,value)&&response(0x10000,value));
    poll(1);assert(!response(0x20008,value));CancelCapture(1);
    ReleaseAll();poll(0);poll(1);TrialIntroMovie(99,0,true,true);
    assert(!response(0x10000,value)&&!response(0x20008,value));intro_gate={};
    ReleaseAll();poll(0);test_focused=false;Poll(0,pad);assert(!response(0x10000,value));test_focused=true;
    ReleaseAll();poll(0);test_open=true;TrialInputPublish();assert(!response(0x10000,value));test_open=false;
    ReleaseAll();poll(0);Poll(0);assert(!response(0x10000,value));
    ReleaseAll();poll(0);poll(1);
    BeginControllerSample(1);Remap(pad,1);AllowControllerDeadzone(1,15);RegisterControllerAxes(0x10000);
    assert(response(0x10000,value)&&value==0); // Reused address now belongs only to P2.
    BeginControllerSample(4);RegisterControllerAxes(0x10000);assert(!response(0x10000,value));
    // A real controller handoff keeps tiny 0% inputs active after the button/stick is released.
    trial_coop::Reset();ReleaseAll();controller_defaults(&controller_config);
    controller_config.stick_deadzone[0]=controller_config.stick_deadzone[1]=0;controller_publish();
    for(unsigned control:{2u,4u}){
        xbox_KeyboardNoteInput();Poll(0,Controller(control));assert(!TrialGameplayKeyboardMode());
        input::Pad tiny;tiny.connected=true;tiny.rx=1;
        Poll(0,tiny);RegisterControllerAxes(0x30000);
        float output=0;assert(NativeControllerResponse(0x30008,.4f,1.f/.45f,output)&&output>0);
        xbox_KeyboardNoteInput();assert(!NativeControllerResponse(0x30008,.4f,1.f/.45f,output));
    }
    controller_defaults(&controller_config);controller_defaults(&second_controller);controller_publish();
    trial_coop::Reset();ReleaseAll();
}
static void CheckControllerKeyboardIsolation(){
    using namespace trial_controls;
    constexpr uint32_t actor=0x10000;
    RAWINPUT raw{};raw.header.dwType=RIM_TYPEMOUSE;
    raw.data.mouse.lLastX=100;raw.data.mouse.lLastY=50;
    for(bool coop:{false,true})for(bool connected:{false,true})for(unsigned legacy:{0u,20u})for(unsigned zone:{31u,0u,15u,30u}){
        trial_coop::Reset();trial_coop::SetActive(coop);ReleaseAll();
        menu_mode=false;gameplay=true;captured=true;intro_gate={};test_presentation=0;
        keyboard_defaults(&keyboard_config);controller_defaults(&controller_config);controller_defaults(&second_controller);
        controller_config.deadzone[0]=controller_config.deadzone[1]=legacy;
        second_loaded=true;controller_config.stick_deadzone[0]=controller_config.stick_deadzone[1]=zone;
        second_controller.stick_deadzone[0]=second_controller.stick_deadzone[1]=0;controller_publish();
        input::Pad noise;noise.connected=connected;noise.lx=1500;noise.ly=-1500;noise.rx=2000;noise.ry=-2500;
        const auto sample=[&](){const auto p=Poll(0,noise);RegisterControllerAxes(0x30000);return p;};
        const auto unchanged=[&](){for(unsigned axis=0;axis<4;++axis){
            float output=123.f;assert(!NativeControllerResponse(0x30000+4*axis,.4f,1.f/.45f,output)&&output==123.f);
        }};
        // Actual raw mouse path, including takeover between pad sampling and evaluation.
        InterlockedExchange(&keyboard_mode,0);sample();
        std::memset(mouse_guest,0,sizeof mouse_guest);
        *reinterpret_cast<float*>(mouse_guest+actor+0x37c)=1.5f;
        dx=dy=spin_dx=spin_dy=0;order_held=false;mouse_sensitivity=400;mouse_invert=0;zoom_scale=1;
        TestMouseMessage(WM_INPUT,reinterpret_cast<intptr_t>(&raw));unchanged();
        sample();unchanged();TestGuestMouse(actor);
        assert(std::fabs(*reinterpret_cast<float*>(mouse_guest+actor+0x688)+.05f)<.000001f);
        assert(std::fabs(*reinterpret_cast<float*>(mouse_guest+actor+0x68c)+.1f)<.000001f);
        // Forward, diagonal, opposed keys and keyboard look all exclude stick adjustment.
        noise.lx=15000;
        for(const char* keys:{"W","WD","WS","AD","J","IK"}){
            std::memset(physical_keys,0,sizeof physical_keys);
            for(const char* key=keys;*key;++key)physical_keys[unsigned(*key)]=true;
            controller_config.stick_deadzone[0]=controller_config.stick_deadzone[1]=31;controller_publish();
            const auto original=sample();
            controller_config.stick_deadzone[0]=controller_config.stick_deadzone[1]=zone;controller_publish();
            InterlockedExchange(&keyboard_mode,0);const auto configured=sample();assert(TrialGameplayKeyboardMode());unchanged();
            assert(original.lx==configured.lx&&original.ly==configured.ly&&original.rx==configured.rx&&original.ry==configured.ry);
            if(coop){
                auto second=noise;second.connected=true;Poll(1,second);RegisterControllerAxes(0x40000);
                float output=0;assert(NativeControllerResponse(0x40008,.4f,1.f/.45f,output)&&output>0);
                unchanged();
            }
        }
    }
    controller_defaults(&controller_config);controller_defaults(&second_controller);controller_publish();
    keyboard_defaults(&keyboard_config);trial_coop::Reset();ReleaseAll();
    puts("Controller deadzones: mouse/keyboard ownership, raw rotation, opposed keys and P2 isolation passed");
}
static void CheckMixedGameplay(){
    using namespace trial_controls;
    trial_coop::Reset();ReleaseAll();actions_loaded[0]=true;mixed_input=0;
    gameplay=captured=true;menu_mode=false;intro_gate={};test_presentation=0;
    keyboard_defaults(&keyboard_config);controller_defaults(&controller_config);
    controller_config.stick_deadzone[0]=controller_config.stick_deadzone[1]=0;controller_publish();
    input::Pad pad;pad.connected=true;pad.ly=24000;pad.rx=9000;pad.analog[7]=255;
    RAWINPUT raw{};raw.header.dwType=RIM_TYPEMOUSE;raw.data.mouse.lLastX=100;raw.data.mouse.lLastY=50;
    constexpr uint32_t actor=0x10000,axes=0x30000;
    const auto angle=[](uint32_t offset)->float&{return *reinterpret_cast<float*>(mouse_guest+actor+offset);};
    for(bool enabled:{false,true}){
        mixed_input=enabled;dx=dy=0;order_held=false;mouse_sensitivity=400;mouse_invert=0;zoom_scale=1;
        std::memset(mouse_guest,0,sizeof mouse_guest);
        angle(0x37c)=1.5f;angle(0x688)=.2f;angle(0x68c)=.3f;
        TestMouseMessage(WM_INPUT,reinterpret_cast<intptr_t>(&raw));
        const auto result=Poll(0,pad);RegisterControllerAxes(axes);
        assert(result.ly>0&&result.analog[7]==255&&!TrialGameplayKeyboardMode());
        TestGuestMouse(actor);
        assert(std::fabs(angle(0x688)-(enabled?.15f:.2f))<.000001f);
        assert(std::fabs(angle(0x68c)-(enabled?.2f:.3f))<.000001f);
        TestGuestMouse(actor);assert(std::fabs(angle(0x68c)-(enabled?.2f:.3f))<.000001f);
    }
    mixed_input=1;ReleaseAll();
    // Every digitally-owned axis is excluded, even when opposing keys cancel to zero.
    for(const char* keys:{"W","WS","AD","J","IK"}){
        ReleaseAll();for(const char* key=keys;*key;++key)physical_keys[unsigned(*key)]=true;
        XBOX_GAMEPAD keyboard;const unsigned mask=keyboard_apply_bindings(&keyboard,true);
        assert(mask);const auto result=Poll(0,pad);RegisterControllerAxes(axes);
        const SHORT key_axes[]={keyboard.sThumbLX,keyboard.sThumbLY,keyboard.sThumbRX,keyboard.sThumbRY};
        const SHORT result_axes[]={result.lx,result.ly,result.rx,result.ry};
        for(unsigned axis=0;axis<4;++axis){
            float value=123;const bool applied=NativeControllerResponse(axes+4*axis,.4f,1.f/.45f,value);
            assert(applied==!(mask&(1u<<axis)));
            if(mask&(1u<<axis))assert(result_axes[axis]==key_axes[axis]);
        }
    }
    ReleaseAll();physical_keys[VK_LBUTTON]=true;pad.buttons=128;pad.analog[7]=0;
    const auto aim_fire=Poll(0,pad);assert((aim_fire.buttons&128)&&aim_fire.analog[7]==255);
    // Remapped physical Reload and keyboard R work; keyboard Interact remains separate.
    ReleaseAll();controller_config.binding[0][0]=2;controller_config.binding[0][1]=0;controller_publish();
    pad={};pad.connected=true;pad.analog[1]=255;
    Poll(0,pad);std::thread([]{Poll(0);}).join();TrialInputPublish();assert(reload_down);
    Poll(0);TrialInputPublish();assert(!reload_down);
    for(unsigned key:{unsigned('R'),unsigned('F')}){
        physical_keys[key]=true;Poll(0);TrialInputPublish();
        assert(reload_down==(key=='R'));physical_keys[key]=false;Poll(0);TrialInputPublish();
    }
    // Disabling the setting and the co-op route restore the existing device gates.
    trial_coop::SetActive(true);ReleaseAll();second_controller.stick_deadzone[1]=0;pad.connected=true;pad.rx=10000;Poll(0,pad);
    assert(!TrialMouseActive());RegisterControllerAxes(axes);xbox_KeyboardNoteInput();
    float value=0;assert(!NativeControllerResponse(axes+8,.4f,1.f/.45f,value));
    Poll(1,pad);RegisterControllerAxes(axes+0x100);assert(NativeControllerResponse(axes+0x108,.4f,1.f/.45f,value));
    trial_coop::Reset();ReleaseAll();Poll(0,pad);test_focused=false;assert(!TrialMouseActive());
    test_focused=true;menu_mode=true;assert(!TrialMouseActive());menu_mode=false;test_open=true;assert(!TrialMouseActive());
    test_open=false;mixed_input=0;assert(!TrialMouseActive());
    controller_defaults(&controller_config);controller_defaults(&second_controller);controller_publish();ReleaseAll();
    puts("Mixed input: default parity, raw mouse plus pad, axis ownership, reload separation and co-op isolation passed");
}
static void CheckMenuDeviceHandoff(){
    trial_coop::Reset();ReleaseAll();menu_mode=true;gameplay=false;captured=false;intro_gate={};
    TrialGraphicsInputChanged();
    for(bool host:{false,true}){
        test_open=host;Poll(0);xbox_KeyboardNoteInput();
        auto held=Controller(0);
        Poll(0,held);assert(!xbox_KeyboardMode());
        float x=0,y=0;int click=1;click_pending=true;
        assert(!ucrr_host_menu_pointer(&x,&y,&click)&&!click&&!click_pending);
        test_focused=false;TrialPointerMessage(WM_KILLFOCUS,0,0);test_focused=true;
        TrialPointerMessage(WM_MOUSEMOVE,0,MAKELPARAM(50,50));assert(!xbox_KeyboardMode());
        TrialPointerMessage(WM_MOUSEMOVE,0,MAKELPARAM(51,50));assert(xbox_KeyboardMode());
        assert(Neutral(Poll(0,held))&&xbox_KeyboardMode());
        held.buttons|=2;Poll(0,held);assert(!xbox_KeyboardMode());
        TrialPointerMessage(WM_MOUSEMOVE,0,MAKELPARAM(51,50));assert(!xbox_KeyboardMode());
        TrialPointerMessage(WM_LBUTTONDOWN,0,0);assert(xbox_KeyboardMode());
        assert(Neutral(Poll(0,held))&&xbox_KeyboardMode());
        Poll(0);Poll(0,held);assert(!xbox_KeyboardMode());
        TrialPointerMessage(WM_MOUSEWHEEL,0,0);assert(!xbox_KeyboardMode());
        TrialPointerMessage(WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);assert(xbox_KeyboardMode());
        auto drift=Controller(4);drift.lx=15000;assert(Neutral(Poll(0,drift))&&xbox_KeyboardMode());
        drift.lx=17000;Poll(0,drift);assert(!xbox_KeyboardMode());
        TrialPointerMessage(WM_RBUTTONDOWN,0,0);assert(xbox_KeyboardMode());
        for(int value:{16001,15000,17000}){drift.lx=value;assert(Neutral(Poll(0,drift))&&xbox_KeyboardMode());}
        drift.lx=-17000;Poll(0,drift);assert(!xbox_KeyboardMode());
        test_open=false;ReleaseAll();test_open=host;
    }
    test_open=false;physical_keys['W']=true;assert(Poll(0).ly>0&&xbox_KeyboardMode());
    auto pad=Controller(0);auto delivered=Poll(0,pad);assert(!xbox_KeyboardMode()&&!delivered.ly);
    TrialPointerMessage(WM_KEYDOWN,'W',intptr_t(1ull<<30));
    delivered=Poll(0,pad);assert(!xbox_KeyboardMode()&&!delivered.ly);
    TrialPointerMessage(WM_KEYDOWN,'Z',0);assert(xbox_KeyboardMode());
    delivered=Poll(0,pad);assert(!delivered.buttons&&delivered.ly>0);
    ReleaseAll();menu_mode=false;gameplay=true;
}
int main(){
    keyboard_init();keyboard_defaults(&keyboard_config);
    controller_init();controller_defaults(&controller_config);controller_publish();
    CheckMouseLook();
    CheckNativeMenuY();
    // Character selection receives the first physical device before the keyboard
    // adapter marks logical port zero connected. Its input cannot hide the page.
    test_open=true;coop_menu_open=true;xbox_KeyboardNoteInput();
    Poll(0);assert(!menu_pad_connected&&xbox_KeyboardMode());
    Poll(0,Controller(0));assert(menu_pad_connected&&menu_pad_buttons==1&&xbox_KeyboardMode());
    const auto menu_calls=menu_pad_calls;Poll(1,Controller(2));assert(menu_pad_calls==menu_calls+1&&menu_pad_port==1);
    assert(Neutral(Poll(0,Controller(8)))&&xbox_KeyboardMode());
    coop_menu_open=false;
    Poll(1);assert(menu_pad_calls==menu_calls+2&&menu_pad_port==0);
    // Unbound, unflagged keys require no physical polling in the release guard.
    // Held transition keys remain blocked until a real release, even without focus.
    ReleaseAll();test_open=true;
    physical_keys[VK_F12]=true;TrialGraphicsInputChanged();
    std::memset(key_queries,0,sizeof(key_queries));
    Poll(0);assert(release_keys[VK_F12]&&key_queries[VK_F12]==1);
    assert(key_queries[VK_F11]==0);
    test_focused=false;physical_keys[VK_F12]=false;
    Poll(0);assert(!release_keys[VK_F12]&&key_queries[VK_F12]==2);
    Poll(0);assert(key_queries[VK_F12]==2&&key_queries[VK_F11]==0);
    // All 255 transition keys are still discovered when a handoff starts.
    physical_keys[VK_F11]=true;TrialGraphicsInputChanged();
    assert(release_keys[VK_F11]);
    std::memset(key_queries,0,sizeof(key_queries));
    Poll(1);assert(key_queries[VK_F11]==0&&release_keys[VK_F11]);
    Poll(0);assert(key_queries[VK_F11]==1&&release_keys[VK_F11]);
    ReleaseAll();menu_mode=false;captured=false;physical_keys['R']=true;
    TrialInputPublish();assert(!conversation_down&&conversation_enabled);
    physical_keys['F']=true;TrialInputPublish();assert(conversation_down&&conversation_enabled);
    for(unsigned blocked=0;blocked<3;++blocked){
        test_focused=blocked!=0;menu_mode=blocked==1;test_open=blocked==2;
        TrialInputPublish();assert(conversation_down&&!conversation_enabled);
    }
    ReleaseAll();
    // Conversation prompts and their exact source-qualified edge query read
    // the rebound interaction slot. Unbound Interact must not fall back to Reload.
    keyboard_config.binding[0][1]='G';physical_keys['F']=true;
    TrialInputPublish();assert(!conversation_down);physical_keys['G']=true;
    TrialInputPublish();assert(conversation_down);ReleaseAll();
    keyboard_config.binding[0][1]=0;physical_keys['R']=true;
    TrialInputPublish();assert(!conversation_down);ReleaseAll();
    keyboard_config.binding[0][1]=256;captured=true;keyboard_wheel_record(WHEEL_DELTA);
    TrialInputPublish();assert(conversation_down);TrialInputPublish();assert(!conversation_down);
    keyboard_defaults(&keyboard_config);
    // Independent firearm sources share the retail selection button but retain
    // direction for its qualified cycle consumer; wheel pulses are repeatable.
    gameplay=true;menu_mode=false;captured=true;ReleaseAll();
    trial_controls::firearm_loaded=true;trial_controls::previous_firearm[0]=257;
    trial_controls::previous_firearm[1]='B';
    const auto firearm_sample=[](input::Pad pad={}){auto result=Poll(0,pad);TrialInputPublish();return result;};
    physical_keys['C']=true;assert(firearm_sample().analog[2]==255&&TrialFirearmDirection()==1);ReleaseAll();
    physical_keys['B']=true;assert(firearm_sample().analog[2]==255&&TrialFirearmDirection()==-1);
    assert(firearm_sample().analog[2]==255&&TrialFirearmDirection()==-1);
    physical_keys['C']=true;assert(firearm_sample().analog[2]==0&&TrialFirearmDirection()==0);ReleaseAll();
    keyboard_wheel_record(-2*WHEEL_DELTA);
    TrialInputPublish();
    for(unsigned pulse=0;pulse<2;++pulse){
        assert(firearm_sample().analog[2]==255&&TrialFirearmDirection()==-1);
        // The guest already cached the press; later polls see the next wheel phase.
        assert(Poll(0).analog[2]==0&&TrialFirearmDirection()==-1);
        TrialInputPublish();assert(TrialFirearmDirection()==0);
    }
    // Connection discovery on another thread cannot replace a short rebound key sample.
    physical_keys['B']=true;assert(Poll(0).analog[2]==255);
    physical_keys['B']=false;
    std::thread([]{assert(Poll(0).analog[2]==0);}).join();
    TrialInputPublish();assert(TrialFirearmDirection()==-1);
    std::thread([]{Poll(0);Poll(1);}).join();
    assert(TrialFirearmDirection()==-1&&TrialFirearmDirection()==-1);
    assert(firearm_sample().analog[2]==0&&TrialFirearmDirection()==0);
    // Both wheel directions, including swapped bindings, use the same publication lifetime.
    for(bool swapped:{false,true})for(int direction:{-1,1}){
        keyboard_config.binding[2][1]=swapped?257:256;
        trial_controls::previous_firearm[0]=swapped?256:257;
        keyboard_wheel_record((swapped?-direction:direction)*WHEEL_DELTA);TrialInputPublish();
        assert(firearm_sample().analog[2]==255&&TrialFirearmDirection()==direction);
        std::thread([]{Poll(0);Poll(1);}).join();
        assert(TrialFirearmDirection()==direction);
        assert(firearm_sample().analog[2]==0&&TrialFirearmDirection()==0);
    }
    keyboard_config.binding[2][1]=0;trial_controls::previous_firearm[0]=257;
    physical_keys['B']=true;test_focused=false;assert(Neutral(firearm_sample())&&TrialFirearmDirection()==0);
    test_focused=true;test_open=true;assert(Neutral(firearm_sample())&&TrialFirearmDirection()==0);ReleaseAll();
    menu_mode=true;physical_keys['B']=true;assert(firearm_sample().analog[2]==0&&TrialFirearmDirection()==0);ReleaseAll();menu_mode=false;
    input::Pad firearm_pad;firearm_pad.connected=true;firearm_pad.analog[2]=255;
    physical_keys['B']=true;assert(firearm_sample(firearm_pad).analog[2]==255&&TrialFirearmDirection()==1);ReleaseAll();
    trial_controls::previous_firearm[0]=VK_XBUTTON2;trial_controls::previous_firearm[1]=0;
    physical_keys[VK_XBUTTON2]=true;captured=false;assert(firearm_sample().analog[2]==0);captured=true;
    assert(firearm_sample().analog[2]==255&&TrialFirearmDirection()==-1);ReleaseAll();
    trial_controls::previous_firearm[0]=0;physical_keys[VK_XBUTTON2]=true;assert(firearm_sample().analog[2]==0);ReleaseAll();
    trial_controls::previous_firearm[0]=257;

    // Only Interact reaches retail A during gameplay, including rebound keys.
    gameplay=true;menu_mode=false;captured=true;ReleaseAll();
    physical_keys['R']=true;TrialInputPublish();assert(reload_down&&reload_enabled&&!conversation_down);assert(Poll(0).analog[0]==0);ReleaseAll();
    physical_keys['F']=true;TrialInputPublish();assert(!reload_down&&conversation_down);assert(Poll(0).analog[0]==255);ReleaseAll();
    keyboard_config.binding[0][1]='G';physical_keys['G']=true;assert(Poll(0).analog[0]==255);ReleaseAll();
    keyboard_config.binding[0][1]=0;physical_keys['R']=true;assert(Poll(0).analog[0]==0);ReleaseAll();
    keyboard_defaults(&keyboard_config);
    // Capture sees raw input before the menu neutralizes/remaps it. It will
    // not bind the opening click or a held controller confirm, and wheel and
    // focus events use the real production message helper.
    test_open=true;physical_keys[VK_LBUTTON]=true;trial_controls::BeginCapture(0);
    Poll(0);assert(!trial_controls::TakeCapture()&&trial_controls::CaptureWaiting());
    physical_keys[VK_LBUTTON]=false;Poll(0);physical_keys[VK_MBUTTON]=true;Poll(0);
    assert(trial_controls::TakeCapture()==VK_MBUTTON&&!trial_controls::CaptureWaiting());
    ReleaseAll();test_open=true;trial_controls::BeginCapture(1);
    input::Pad idle;idle.connected=true;
    Poll(0,Controller(2));assert(!trial_controls::TakeCapture());Poll(0,idle);
    Poll(0,Controller(3));assert(trial_controls::TakeCapture()==8);
    trial_controls::BeginCapture(0);Poll(0);
    ControlsCaptureMessage(WM_MOUSEWHEEL,MAKEWPARAM(0,0));assert(!trial_controls::TakeCapture());
    ControlsCaptureMessage(WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA));assert(trial_controls::TakeCapture()==257);
    trial_controls::BeginCapture(0);Poll(0);ControlsCaptureMessage(WM_KILLFOCUS,0);
    assert(!trial_controls::CaptureWaiting()&&!trial_controls::TakeCapture());
    // Each capture listens only to its player's physical sources. One player
    // can bind a key while the other binds a controller without sharing events.
    ReleaseAll();test_open=true;trial_coop::SetActive(true);
    physical_keys['W']=true;trial_controls::BeginCapture(0,0);trial_controls::BeginCapture(1,1);
    Poll(1,idle);
    Poll(0,Controller(3));assert(!trial_controls::TakeCapture(1));
    Poll(1,Controller(2));assert(trial_controls::TakeCapture(1)==1);
    assert(trial_controls::CaptureWaiting(0));
    physical_keys['W']=false;Poll(0);physical_keys['G']=true;Poll(0);
    assert(trial_controls::TakeCapture(0)=='G');
    trial_controls::BeginCapture(1,1);Poll(1,idle);
    ControlsCaptureMessage(WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA));
    Poll(0,Controller(2));assert(!trial_controls::TakeCapture(1));
    Poll(1);assert(!trial_controls::CaptureWaiting(1)); // Unplug cancels capture.
    trial_controls::BeginCapture(0,1);assert(!trial_controls::CaptureWaiting(1));
    trial_controls::BeginCapture(1,1);Poll(1,idle);
    trial_controls::BeginCapture(0,0);ControlsCaptureMessage(WM_KILLFOCUS,0);
    assert(!trial_controls::CaptureWaiting(0)&&!trial_controls::CaptureWaiting(1));
    trial_controls::BeginCapture(1,2);assert(!trial_controls::CaptureWaiting(2)&&!trial_controls::TakeCapture(2));
    trial_coop::Reset();ReleaseAll();test_open=true;
    // Pre-game P2 configuration uses the one controller on logical zero.
    // Logical one's normal disconnected poll cannot cancel that capture, and
    // the opening press must still be released before a new binding is read.
    trial_controls::BeginCapture(1,1);
    Poll(0,Controller(2));Poll(1);
    assert(trial_controls::CaptureWaiting(1)&&!trial_controls::TakeCapture(1));
    Poll(0,idle);Poll(1);Poll(0,Controller(3));
    assert(trial_controls::TakeCapture(1)==8&&!trial_controls::CaptureWaiting(1));
    trial_controls::BeginCapture(1,1);Poll(0,idle);Poll(1,Controller(2));
    assert(trial_controls::CaptureWaiting(1)&&!trial_controls::TakeCapture(1));
    Poll(0);assert(!trial_controls::CaptureWaiting(1)); // Physical controller disconnected.
    Poll(0,idle);Poll(1,idle);
    trial_controls::BeginCapture(1,1);Poll(1,idle);Poll(0,Controller(2));
    assert(trial_controls::CaptureWaiting(1)&&!trial_controls::TakeCapture(1));
    Poll(1,Controller(3));assert(trial_controls::TakeCapture(1)==8);
    trial_controls::BeginCapture(1,1);Poll(1,idle);Poll(1);
    assert(!trial_controls::CaptureWaiting(1)); // Do not transfer capture on unplug.
    trial_controls::CancelCapture(2);
    ReleaseAll();
    // Shared in-game cinematics retain P1's original camera controls, block P2
    // gameplay and health use, and preserve the configured P2 Pause binding.
    trial_coop::SetActive(true);test_presentation=2;gameplay=true;menu_mode=false;
    trial_controls::LoadSecond();const auto second_before=trial_controls::second_controller;
    trial_controls::second_controller.binding[8][0]=1; // A -> Pause
    trial_controls::second_controller.binding[8][1]=0;
    input::Pad cinematic_input=Controller(3);cinematic_input.analog[0]=255;cinematic_input.lx=22000;
    auto shared=Poll(1,cinematic_input);assert(shared.buttons==16);
    shared.buttons=0;assert(Neutral(shared)&&!health_down[1]&&!health_allowed[1]);
    assert(Neutral(Poll(1,cinematic_input))); // Held Pause is also release-gated.
    physical_keys['W']=true;assert(Poll(0).ly==32767);physical_keys['W']=false;
    test_presentation=1;
    assert(Neutral(Poll(1,cinematic_input))); // Held fire/movement cannot leak into the split view.
    Poll(1,idle);auto resumed=Poll(1,cinematic_input);
    assert((resumed.buttons&16)&&resumed.analog[7]==255&&resumed.lx==22000);
    trial_controls::second_controller=second_before;test_presentation=0;trial_coop::Reset();ReleaseAll();
    Open();physical_keys['W']=physical_keys[VK_LBUTTON]=true;
    for(int port=0;port<4;++port){
        auto p=Controller(0);p.analog[0]=255;p.lx=20000;p.ry=-25000;
        assert(Neutral(Poll(port,p)));assert(Poll(port,p).connected);
        if(port)assert(!Poll(port).connected);
    }
    test_focused=false;
    for(int port=0;port<4;++port)assert(Neutral(Poll(port,Controller(0))));
    test_focused=true;

    // Closing key/click stays consumed until released, then original bindings
    // resume unchanged. This also exercises the real consumed-click latch.
    const int keys[]={'W','F',VK_ESCAPE,VK_LBUTTON,VK_RBUTTON};
    for(int key:keys){
        Open();physical_keys[key]=true;Close();
        assert(Neutral(Poll(0)));assert(Neutral(Poll(0)));
        physical_keys[key]=false;assert(Neutral(Poll(0)));
        physical_keys[key]=true;assert(!Neutral(Poll(0)));
        physical_keys[key]=false;assert(Neutral(Poll(0)));
    }
    // A consumed Back key cannot block a new movement/confirm input.
    Open();physical_keys['Q']=true;Close();physical_keys['W']=true;
    assert(Poll(0).ly==32767);physical_keys['Q']=physical_keys['W']=false;
    assert(Neutral(Poll(0)));physical_keys['W']=true;assert(Poll(0).ly==32767);

    for(int port=0;port<4;++port)for(unsigned control=0;control<12;++control){
        Open();auto held=Controller(control);assert(Neutral(Poll(port,held)));Close();
        assert(Neutral(Poll(port,held)));assert(Neutral(Poll(port,held)));
        auto released=held;released.buttons=0;for(auto& v:released.analog)v=0;
        released.lx=released.ly=released.rx=released.ry=0;
        assert(Neutral(Poll(port,released)));
        auto resumed=Poll(port,held);assert(!Neutral(resumed)&&resumed.connected);
    }
    // Releasing port 0 cannot unlock a still-held controller on another port.
    Open();for(int port=1;port<4;++port)Poll(port,Controller(0));Close();assert(Neutral(Poll(0)));
    for(int port=1;port<4;++port)assert(Neutral(Poll(port,Controller(0))));
    physical_keys['W']=true;assert(Poll(0).ly==32767);physical_keys['W']=false;
    for(int port=1;port<4;++port){assert(Neutral(Poll(port)));assert(Poll(port,Controller(0)).buttons==1);}

    // Real stick noise below the runtime deadzone must not strand the page.
    Open();Close();auto drift=Controller(4);drift.lx=500;
    Poll(0,drift);assert(Poll(0,Controller(0)).buttons==1);
    Open();Poll(0,Controller(0));Close();test_focused=false;assert(Neutral(Poll(0,Controller(0))));
    test_focused=true;assert(Neutral(Poll(0,Controller(0))));
    assert(Neutral(Poll(0)));assert(Poll(0,Controller(0)).buttons==1);

    // Difficulty handoff: an unrelated stuck key and drifting stick must not
    // silence Enter, A, or navigation. Only the closing press stays consumed.
    Open();physical_keys[VK_F12]=true;physical_keys[VK_LBUTTON]=true;
    auto noisy=Controller(4);noisy.analog[7]=1;Poll(0,noisy);Close();
    menu_mode=true;physical_keys[VK_RETURN]=true;
    auto confirm=Poll(0,noisy);assert(confirm.analog[0]==255&&confirm.lx==0);
    physical_keys[VK_RETURN]=false;
    noisy.analog[0]=255;assert(Poll(0,noisy).analog[0]==255);
    noisy.buttons=2;assert(Poll(0,noisy).buttons&2);
    physical_keys[VK_LBUTTON]=false;ReleaseAll();

    // Existing keyboard menu/gameplay Escape mappings and negative axes survive.
    ReleaseAll();menu_mode=true;physical_keys[VK_ESCAPE]=true;
    assert(Poll(0).analog[1]==255);physical_keys[VK_ESCAPE]=false;
    menu_mode=false;physical_keys['A']=true;assert(Poll(0).lx==-32767);
    physical_keys['A']=false;physical_keys[VK_ESCAPE]=true;assert(Poll(0).buttons&16);
    // The same Escape press cannot immediately back out of the pause menu.
    menu_mode=true;assert(!Poll(0).analog[1]);
    physical_keys[VK_ESCAPE]=false;Poll(0);
    physical_keys[VK_ESCAPE]=true;assert(Poll(0).analog[1]==255);
    physical_keys[VK_ESCAPE]=false;Poll(0);
    physical_keys[VK_RETURN]=true;assert(Poll(0).buttons&16);
    menu_mode=false;assert(!(Poll(0).buttons&16));
    // Suppress keyboard Start only: a controller still pauses normally.
    assert(Poll(0,Controller(1)).buttons&16);
    physical_keys[VK_RETURN]=false;
    keyboard_config.binding[8][0]='P';physical_keys['P']=true;assert(Poll(0).buttons&16);
    physical_keys['P']=false;keyboard_defaults(&keyboard_config);
    // Physical menu navigation remains standard after gameplay remapping.
    controller_config.binding[7][0]=1;controller_config.binding[0][0]=0;controller_publish();
    menu_mode=false;auto remapped=Poll(0,Controller(2));assert(remapped.analog[7]==255&&!remapped.analog[0]);
    menu_mode=true;auto original_menu=Poll(0,Controller(2));assert(original_menu.analog[0]==255&&!original_menu.analog[7]);
    menu_mode=false;controller_defaults(&controller_config);controller_publish();

    // Right-click Back is event-backed: a complete tap between title polls
    // still supplies exactly one B press, and no gameplay action is remapped.
    ReleaseAll();intro_gate={};menu_mode=true;captured=false;
    TestMenuRightButton(true);TestMenuRightButton(false);
    assert(Poll(0).analog[1]==255);assert(Neutral(Poll(0)));
    physical_keys[VK_RBUTTON]=true;TestMenuRightButton(true);
    assert(Poll(0).analog[1]==255);assert(Neutral(Poll(0)));
    TestMenuRightButton(true);assert(Neutral(Poll(0))); // repeated down is not a new click
    menu_mode=false;captured=true;
    assert(Neutral(Poll(0))&&menu_right_consumed); // closing hold cannot fire secondary
    physical_keys[VK_RBUTTON]=false;TestMenuRightButton(false);assert(Neutral(Poll(0)));
    physical_keys[VK_RBUTTON]=true;TestMenuRightButton(true);
    const auto gameplay_right=Poll(0);assert(!Neutral(gameplay_right)&&!gameplay_right.analog[1]);
    XBOX_GAMEPAD expected_right;keyboard_apply_bindings(&expected_right,captured);
    assert(gameplay_right.buttons==expected_right.wButtons);
    for(unsigned i=0;i<8;++i)assert(gameplay_right.analog[i]==expected_right.bAnalogButtons[i]);
    physical_keys[VK_RBUTTON]=false;TestMenuRightButton(false);Poll(0);
    // Host-owned menus consume their own ImGui click; never queue a second
    // legacy Back, including a click held while native ownership disappears.
    menu_mode=true;test_open=true;physical_keys[VK_RBUTTON]=true;TestMenuRightButton(true);
    assert(!menu_right_pending&&menu_right_consumed&&Neutral(Poll(0)));
    test_open=false;assert(Neutral(Poll(0)));
    menu_mode=false;assert(Neutral(Poll(0)));
    physical_keys[VK_RBUTTON]=false;TestMenuRightButton(false);Poll(0);
    // Original intro playback and focus loss do not acquire menu Back.
    menu_mode=true;intro_gate.Context(0x600000,1,true,true);
    TestMenuRightButton(true);TestMenuRightButton(false);assert(!menu_right_pending);
    intro_gate={};test_focused=false;TestMenuRightButton(true);TestMenuRightButton(false);
    assert(!menu_right_pending);test_focused=true;assert(Neutral(Poll(0)));
    ReleaseAll();
    ReleaseAll();menu_mode=true;physical_keys[VK_RETURN]=true;
    assert(Poll(0).analog[0]==255); // Original difficulty modal consumes A.
    ReleaseAll();assert(!Poll(0).analog[0]);
    // Detection must run before a native menu consumes the physical pad.
    ReleaseAll();menu_mode=true;
    for(bool native_menu:{false,true})for(unsigned control=0;control<12;++control){
        test_open=native_menu;xbox_KeyboardNoteInput();assert(xbox_KeyboardMode());
        Poll(0,Controller(control));assert(!xbox_KeyboardMode());
        // Real keyboard/mouse event handler performs this same ownership call.
        xbox_KeyboardNoteInput();Poll(0);assert(xbox_KeyboardMode());
    }
    test_open=false;test_focused=false;xbox_KeyboardNoteInput();
    Poll(0,Controller(0));assert(xbox_KeyboardMode());test_focused=true;
    // Actual adapter observes raw physical inputs before neutralizing an intro
    // pad; neither a held skip nor its closing frame can activate the next menu.
    for(int key:{VK_RETURN,VK_LBUTTON,int('R')}){
        intro_gate={};ReleaseAll();menu_mode=true;
        intro_gate.Context(0x600000,1,true,true);physical_keys[key]=true;
        assert(Neutral(Poll(0)));intro_gate.Advance(.65f);assert(intro_gate.Take(0x600000,0));
        intro_gate.Close(0x600000);assert(Neutral(Poll(0)));
        intro_gate.Context(0x600000,2,true,true);assert(Neutral(Poll(0)));
        assert(!intro_gate.Take(0x600000,0));physical_keys[key]=false;Poll(0);
        physical_keys[key]=true;assert(Neutral(Poll(0)));intro_gate.Advance(.65f);assert(intro_gate.Take(0x600000,0));
        intro_gate.Close(0x600000);physical_keys[key]=false;Poll(0);
        physical_keys[key]=true;
        if(key!=VK_LBUTTON)assert(!Neutral(Poll(0))); // menu mouse goes through pointer path
    }
    for(int port=0;port<4;++port){
        intro_gate={};ReleaseAll();intro_gate.Context(0x600000,1,true,true);
        assert(Neutral(Poll(port,Controller(1)))&&intro_gate.Take(0x600000,unsigned(port)));
        intro_gate.Close(0x600000);assert(Neutral(Poll(port,Controller(1))));
        Poll(port);assert(Poll(port,Controller(1)).buttons&16);
    }
    intro_gate={};ReleaseAll();
    // The accepted CONTROL action adapter capped the full digital diagonal.
    // Compare the actual pad adapter against that exact helper for every WASD
    // combination, including opposite-key cancellation and the signed endpoint.
    gameplay=true;menu_mode=false;
    const int movement_keys[]={'A','D','W','S'};
    for(unsigned mask=0;mask<16;++mask){
        ReleaseAll();
        for(unsigned i=0;i<4;++i)physical_keys[movement_keys[i]]=(mask>>i)&1;
        XBOX_GAMEPAD old;keyboard_apply_bindings(&old,captured);
        auto p=Poll(0);
        const float x=ucrr_host_stick_value(p.lx),y=ucrr_host_stick_value(p.ly);
        if(old.sThumbLX&&old.sThumbLY){
            assert(std::abs(x-ucrr_host_stick_axis(old.sThumbLX,old.sThumbLY,0,7849))<0.00006f);
            assert(std::abs(y-ucrr_host_stick_axis(old.sThumbLX,old.sThumbLY,1,7849))<0.00006f);
            assert(x*x+y*y<=1.f&&x*x+y*y>0.9998f);
            // Releasing one direction immediately restores full straight input.
            physical_keys['A']=physical_keys['D']=false;
            assert(Poll(0).ly==old.sThumbLY);
        }else assert(p.lx==old.sThumbLX&&p.ly==old.sThumbLY);
    }
    // Rebound movement uses the same policy; keyboard look remains unchanged.
    ReleaseAll();auto saved_bindings=keyboard_config;
    keyboard_config.binding[17][0]='Z';keyboard_config.binding[18][0]='P';
    physical_keys['Z']=physical_keys['P']=physical_keys['L']=physical_keys['I']=true;
    auto rebound=Poll(0);assert(rebound.lx==23169&&rebound.ly==23169);
    assert(rebound.rx==32767&&rebound.ry==32767);keyboard_config=saved_bindings;
    // Never rescale a physical pad, another port, menu navigation or look.
    ReleaseAll();
    for(int port=0;port<4;++port)for(int sign:{-1,1}){
        input::Pad raw;raw.connected=true;raw.lx=sign*32767;raw.ly=sign*32767;
        raw.rx=-21345;raw.ry=17543;raw.buttons=64;raw.analog[3]=171;
        auto p=Poll(port,raw);
        assert(p.lx==raw.lx&&p.ly==raw.ly&&p.rx==raw.rx&&p.ry==raw.ry);
        assert(p.buttons==raw.buttons&&p.analog[3]==raw.analog[3]);
    }
    physical_keys['W']=physical_keys['D']=true;menu_mode=true;
    assert(Poll(0).lx==32767&&Poll(0).ly==32767);
    menu_mode=false;test_focused=false;assert(Neutral(Poll(0)));
    ReleaseAll();
    // A press and release between polls must reach the original title once.
    gameplay=false;menu_mode=false;captured=false;
    menu_key_taps.Event(VK_RETURN,true,false,true);
    menu_key_taps.Event(VK_RETURN,false,false,true);
    assert(Neutral(Poll(0))); // device discovery cannot consume the tap
    intro_gate.held[0]=intro_gate.consumed[0]=true; // released intro press
    TrialMenuKeysBegin();
    assert(Poll(0).buttons&16);
    assert(!intro_gate.consumed[0]);
    assert(Poll(0).buttons&16); // stable for this original input pass
    TrialMenuKeysEnd();TrialMenuKeysBegin();assert(Neutral(Poll(0)));TrialMenuKeysEnd();
    menu_mode=true;
    menu_key_taps.Event(VK_RETURN,true,false,true);menu_key_taps.Event(VK_RETURN,false,false,true);
    TrialMenuKeysBegin();assert(Poll(0).analog[0]==255);TrialMenuKeysEnd();
    TrialMenuKeysReset();TrialMenuKeysBegin();assert(Neutral(Poll(0)));TrialMenuKeysEnd();
    gameplay=true;menu_mode=false;
    menu_key_taps.Event(VK_RETURN,true,false,true);menu_key_taps.Event(VK_RETURN,false,false,true);
    TrialMenuKeysBegin();assert(Neutral(Poll(0)));TrialMenuKeysEnd();
    // Gameplay keeps a brief real key press for one original input update.
    // This neither lengthens physical holds nor invents movement between taps.
    gameplay=false;menu_mode=true;
    menu_key_taps.Event('W',true,false,true);menu_key_taps.Event('W',false,false,true);
    TrialGameplay();TrialMenuKeysBegin();assert(Neutral(Poll(0)));TrialMenuKeysEnd();
    menu_key_taps.Event('W',true,false,true);menu_key_taps.Event('W',false,false,true);
    assert(Neutral(Poll(0)));
    TrialMenuKeysBegin();assert(Poll(0).ly==32767);assert(Poll(0).ly==32767);TrialMenuKeysEnd();
    TrialMenuKeysBegin();assert(Neutral(Poll(0)));TrialMenuKeysEnd();
    menu_key_taps.Event('W',true,false,true);menu_key_taps.Event('W',false,false,true);
    menu_key_taps.Event('D',true,false,true);menu_key_taps.Event('D',false,false,true);
    TrialMenuKeysBegin();auto tapped_diagonal=Poll(0);
    assert(tapped_diagonal.lx==23169&&tapped_diagonal.ly==23169);TrialMenuKeysEnd();
    TrialMenuKeysBegin();assert(Neutral(Poll(0)));TrialMenuKeysEnd();
    // A pause/resume handoff cannot carry an old key into its new owner.
    menu_key_taps.Event(VK_ESCAPE,true,false,true);menu_key_taps.Event(VK_ESCAPE,false,false,true);
    TrialMenuKeysBegin();assert(Poll(0).buttons&16);TrialMenuKeysEnd();
    TrialMenuKeysBegin();assert(Neutral(Poll(0)));TrialMenuKeysEnd();
    menu_key_taps.Event('W',true,false,true);menu_key_taps.Event('W',false,false,true);
    ucrr_host_menu_mode(1);TrialMenuKeysBegin();assert(Neutral(Poll(0)));TrialMenuKeysEnd();
    menu_key_taps.Event('R',true,false,true);menu_key_taps.Event('R',false,false,true);
    ucrr_host_menu_mode(0);TrialMenuKeysBegin();assert(Neutral(Poll(0)));TrialMenuKeysEnd();
    for(bool native_owner:{false,true}){
        menu_key_taps.Event('W',true,false,true);menu_key_taps.Event('W',false,false,true);
        test_open=native_owner;test_focused=native_owner;
        TrialMenuKeysBegin();assert(Neutral(Poll(0)));TrialMenuKeysEnd();
        test_open=false;test_focused=true;
        TrialMenuKeysBegin();assert(Neutral(Poll(0)));TrialMenuKeysEnd();
    }
    ReleaseAll();
    // Simultaneous co-op devices: the second logical port keeps its original
    // analog controls and cannot steal keyboard presentation or acquire player
    // one's movement, interaction, reload, firearm or orders input.
    intro_gate={};gameplay=true;menu_mode=false;captured=true;
    keyboard_defaults(&keyboard_config);
    trial_coop::SetActive(true);
    trial_controls::LoadSecond();controller_defaults(&trial_controls::second_controller);
    for(int key:{int('W'),int('F'),int('R'),int('C'),VK_LBUTTON})physical_keys[key]=true;
    order_buttons=4;xbox_KeyboardNoteInput();TrialInputPublish();order_buttons=4;
    auto first=Poll(0);
    assert(first.ly==32767&&first.analog[0]==255&&first.analog[2]==255);
    assert(first.buttons&4);assert(conversation_down&&reload_down);
    const int first_direction=TrialFirearmDirection();
    input::Pad second;second.connected=true;second.buttons=2;
    second.analog[0]=173;second.analog[2]=191;second.analog[7]=123;
    second.lx=-21000;second.ly=-23000;second.rx=26000;second.ry=-29000;
    for(unsigned pass=0;pass<3;++pass){
        const auto actual=Poll(1,second);
        assert(actual.connected&&actual.buttons==second.buttons);
        assert(!std::memcmp(actual.analog,second.analog,sizeof second.analog));
        assert(actual.lx==second.lx&&actual.ly==second.ly&&actual.rx==second.rx&&actual.ry==second.ry);
        assert(xbox_KeyboardMode()&&TrialFirearmDirection()==first_direction);
    }
    assert(Neutral(Poll(1))); // A disconnected second controller gains no keys.
    ReleaseAll();captured=true;physical_keys['H']=true;Poll(0);
    assert(health_down[0]&&health_allowed[0]&&!health_down[1]);
    trial_controls::health_loaded[1]=true;trial_controls::health_binding[1][1][0]=12;
    second={};second.connected=true;second.buttons=128;Poll(1,second);
    assert(health_down[1]&&health_allowed[1]);
    test_open=true;Poll(0);Poll(1,second);
    assert(!health_down[0]&&!health_down[1]&&!health_allowed[0]&&!health_allowed[1]);
    assert(!aim_cycle[0]&&!aim_cycle[1]&&!aim_allowed[0]&&!aim_allowed[1]);
    test_open=false;test_focused=false;Poll(0);Poll(1,second);
    assert(!health_allowed[0]&&!health_allowed[1]);test_focused=true;
    // The extra magnification key uses each player's physical bindings, while
    // their normal Zoom action still passes through the original remapper.
    ReleaseAll();captured=true;menu_mode=false;gameplay=true;
    trial_controls::aim_loaded[0]=trial_controls::aim_loaded[1]=true;
    trial_controls::scope_zoom[0][0][0]='N';trial_controls::scope_zoom[1][1][0]=11;
    physical_keys['N']=true;Poll(0);Poll(1);
    assert(aim_cycle[0]&&aim_allowed[0]&&!aim_cycle[1]&&aim_allowed[1]);
    second={};second.connected=true;second.buttons=64;Poll(1,second);
    assert(aim_cycle[1]&&aim_allowed[1]);physical_keys['N']=false;Poll(0);
    assert(!aim_cycle[0]&&aim_cycle[1]);
    test_presentation=2;Poll(0);Poll(1,second);
    assert(!aim_allowed[0]&&!aim_allowed[1]);test_presentation=0;
    test_focused=false;Poll(0);Poll(1,second);assert(!aim_allowed[0]&&!aim_allowed[1]);test_focused=true;
    TrialGraphicsInputChanged();assert(!aim_cycle[0]&&!aim_cycle[1]&&!aim_allowed[0]&&!aim_allowed[1]);
    trial_coop::Reset();order_buttons=0;ReleaseAll();
    assert(trial_coop::Request(trial_coop::Character::TZero,trial_coop::Character::TZero,true));
    trial_coop::SetActive(true);gameplay=true;menu_mode=false;captured=false;
    controller_defaults(&controller_config);controller_defaults(&trial_controls::second_controller);
    input::Pad primary{};primary.connected=true;primary.lx=23000;primary.rx=-26000;primary.analog[7]=201;
    input::Pad partner{};partner.connected=true;partner.lx=-22000;partner.rx=28000;partner.analog[6]=155;
    for(unsigned i=0;i<3;++i){
        const auto a=Poll(0,primary),b=Poll(1,partner);
        assert(a.lx==23000&&a.rx==-26000&&a.analog[7]==201&&!a.analog[6]);
        assert(b.lx==-22000&&b.rx==28000&&b.analog[6]==155&&!b.analog[7]);
        assert(!xbox_KeyboardMode());
    }
    trial_coop::Reset();ReleaseAll();
    for(unsigned player=0;player<2;++player){
        ReleaseAll();trial_coop::SetActive(true);trial_coop::ResetPauseOwner();
        trial_coop::pause_state.Sample(false,false);trial_coop::pause_state.Sample(player==0,player==1);
        trial_coop::pause_state.Consume(true);trial_coop::pause_state.Enter();
        xbox_KeyboardNoteInput();assert(TrialGameplayKeyboardMode()&&xbox_KeyboardMode()==int(player==0));
        menu_mode=true;gameplay=true;captured=false;Poll(0);Poll(1); // ownership handoff
        const unsigned calls=menu_pad_calls;
        input::Pad controller;controller.connected=true;controller.analog[0]=255;controller.ly=25000;
        physical_keys[VK_RETURN]=true;physical_keys['W']=true;
        const auto key=Poll(0),pad=Poll(1,controller);
        if(player==1){
            assert(Neutral(key)&&!Neutral(pad));assert(!keyboard_key_down(VK_RETURN));
            assert(menu_pad_calls==calls+1&&menu_pad_connected);
            menu_right_pending=true;assert(!TrialMenuRightBack());
        }else{
            assert(key.analog[0]==255&&Neutral(pad));assert(keyboard_key_down(VK_RETURN));
            assert(menu_pad_calls==calls+1&&!menu_pad_connected);
        }
        assert(trial_coop::PauseOwner()==int(player));
        test_open=true;assert(Neutral(Poll(0))&&Neutral(Poll(1,controller)));
        trial_coop::ResetPauseOwner();ReleaseAll();assert(!trial_coop::PauseBlocksKeyboard()&&xbox_KeyboardMode());
        trial_coop::Reset();
    }
    for(unsigned player=0;player<2;++player){
        ReleaseAll();trial_coop::ResetPauseOwner();
        assert(trial_coop::Request(trial_coop::Character::TZero,trial_coop::Character::TZero,true));
        trial_coop::SetActive(true);
        trial_coop::pause_state.Sample(false,false);trial_coop::pause_state.Sample(player==0,player==1);
        trial_coop::pause_state.Consume(true);trial_coop::pause_state.Enter();
        xbox_KeyboardNoteInput();assert(!xbox_KeyboardMode()&&trial_coop::PauseBlocksKeyboard());
        menu_mode=true;gameplay=true;captured=false;Poll(0);Poll(1);
        input::Pad controller;controller.connected=true;controller.analog[0]=255;controller.ly=25000;
        physical_keys[VK_RETURN]=true;
        assert(Neutral(Poll(1-player,controller))&&!Neutral(Poll(player,controller)));
        assert(menu_pad_port==player&&menu_pad_connected&&!keyboard_key_down(VK_RETURN));
        trial_coop::ResetPauseOwner();trial_coop::Reset();ReleaseAll();
    }
    CheckControllerDeadzones();
    CheckControllerKeyboardIsolation();
    CheckMixedGameplay();
    trial_controls::mixed_input=1;CheckMenuDeviceHandoff();trial_controls::mixed_input=0;
    std::puts("graphics input: actual pad/keyboard ownership, focus, all ports, held keys/clicks/sticks and release handoff passed");
    HealthGestures();
    CheckPlayerActions();
    CheckRagdollDragInput();
    CheckMenuDeviceHandoff();
    CheckCaptureMessages();
    CheckWeaponWheelInput();
    // The objectives toggle samples the configured action before menu input
    // is cleared, including a rebound keyboard key and controller button.
    trial_coop::SetActive(false);trial_coop::ResetPauseOwner();
    ReleaseAll();intro_gate={};test_open=true;test_focused=true;menu_mode=true;
    trial_controls::CancelCapture(0);
    keyboard_config.binding[9][0]='J';keyboard_config.binding[9][1]=0;
    physical_keys['J']=true;Poll(0);assert(objectives_down);
    physical_keys['J']=false;Poll(0);assert(!objectives_down);
    controller_config.binding[9][0]=9;controller_config.binding[9][1]=0;
    {input::Pad p{};p.connected=true;p.buttons=16;Poll(0,p);assert(objectives_down);}
    Poll(0);assert(!objectives_down);
    test_open=false;
    CheckManualDevices();
}
