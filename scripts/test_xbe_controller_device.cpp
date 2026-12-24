#include "app/app.h"
#include "core/input.h"
#include <SDL3/SDL.h>
#include "xbe_controller_device.h"
#include "xbe_coop.h"
#include "xbe_coop_input.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"FAIL %d: %s (%s)\n",__LINE__,#x,SDL_GetError());std::exit(1);}}while(0)
namespace app { extern const GameInfo kGame={}; }

struct VirtualPad {
    SDL_JoystickID id{};
    SDL_Joystick* stick{};
    std::atomic<Uint16> rumble{};
    void Attach(const char* name,int16_t x,SDL_GamepadButton button){
        SDL_VirtualJoystickDesc desc{};SDL_INIT_INTERFACE(&desc);
        desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;desc.naxes=SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;desc.name=name;desc.userdata=this;
        desc.Rumble=[](void* ref,Uint16 left,Uint16)->bool{
            static_cast<VirtualPad*>(ref)->rumble=left;return true;
        };
        id=SDL_AttachVirtualJoystick(&desc);CHECK(id);
        stick=SDL_OpenJoystick(id);CHECK(stick);
        CHECK(SDL_SetJoystickVirtualButton(stick,button,true));
        CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_LEFTX,x));
        CHECK(SDL_SetJoystickVirtualAxis(stick,SDL_GAMEPAD_AXIS_LEFTY,-x));
    }
    void Detach(){
        SDL_CloseJoystick(stick);CHECK(SDL_DetachVirtualJoystick(id));
    }
};

static void Update(){
    SDL_UpdateJoysticks();SDL_Delay(5); // Poll throttles discovery to once per millisecond.
}
static void Sample(int first,int second){
    Update();
    for(int port=0;port<4;++port){
        const int x=port==0?first:port==1?second:0;
        const auto p=input::Poll(port);
        CHECK(p.connected==(x!=0)&&p.lx==x&&p.ly==(x?x-1:0));
        CHECK(p.analog[0]==(x>0?255:0)&&p.analog[1]==(x<0?255:0));
    }
}

int main(){
    CHECK(trial_controller::Identify(SDL_GAMEPAD_TYPE_PS4)==trial_controller::PS4);
    CHECK(trial_controller::Identify(SDL_GAMEPAD_TYPE_PS5)==trial_controller::PS5);
    CHECK(trial_controller::Identify(SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO)==trial_controller::Nintendo);
    CHECK(trial_controller::Identify(SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR)==trial_controller::Nintendo);
    CHECK(trial_controller::Identify(SDL_GAMEPAD_TYPE_UNKNOWN)==trial_controller::Xbox);
    CHECK(SDL_GetHintBoolean(SDL_HINT_XINPUT_ENABLED,true));
    // Isolate this process so real devices cannot claim a slot or receive rumble.
    for(auto hint:{SDL_HINT_JOYSTICK_WGI,SDL_HINT_JOYSTICK_DIRECTINPUT,SDL_HINT_XINPUT_ENABLED,
                   SDL_HINT_JOYSTICK_HIDAPI,SDL_HINT_JOYSTICK_RAWINPUT,SDL_HINT_JOYSTICK_GAMEINPUT})
        CHECK(SDL_SetHintWithPriority(hint,"0",SDL_HINT_OVERRIDE));
    input::Init();Sample(0,0);
    CHECK(!SDL_GetHintBoolean("SDL_GAMECONTROLLER_USE_BUTTON_LABELS",true));
    CHECK(SDL_GetGamepadButtonLabelForType(SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO,SDL_GAMEPAD_BUTTON_SOUTH)==SDL_GAMEPAD_BUTTON_LABEL_B);
    CHECK(SDL_GetGamepadButtonLabelForType(SDL_GAMEPAD_TYPE_PS5,SDL_GAMEPAD_BUTTON_WEST)==SDL_GAMEPAD_BUTTON_LABEL_SQUARE);
    VirtualPad a,b;
    a.Attach("Pad A",20000,SDL_GAMEPAD_BUTTON_SOUTH);
    CHECK(SDL_SetJoystickVirtualButton(a.stick,SDL_GAMEPAD_BUTTON_DPAD_DOWN,true));
    Sample(20000,0);CHECK(input::Poll(0).buttons&2);
    CHECK(trial_coop::Request());Sample(20000,0); // Campaign setup still owns the first pad.
    trial_coop::SetActive(true);Sample(0,20000);CHECK(input::Poll(1).buttons&2);
    input::Rumble(0,5000,0);CHECK(!a.rumble);
    input::Rumble(1,6000,0);CHECK(a.rumble==6000);
    input::Rumble(1,0,0);CHECK(!a.rumble);
    b.Attach("Pad B",-22000,SDL_GAMEPAD_BUTTON_EAST);
    Sample(0,20000); // A late attachment must not move the current player.
    trial_coop::Reset();Sample(20000,-22000);

    CHECK(trial_coop::Request(trial_coop::Character::TZero,trial_coop::Character::TZero,true));
    Sample(20000,-22000);
    trial_coop::SetActive(true);Sample(20000,-22000);
    input::Rumble(0,7000,0);CHECK(a.rumble==7000&&!b.rumble);
    input::Rumble(1,8000,0);CHECK(a.rumble==7000&&b.rumble==8000);
    input::Rumble(0,0,0);input::Rumble(1,0,0);
    CHECK(SDL_SetJoystickVirtualButton(a.stick,SDL_GAMEPAD_BUTTON_SOUTH,false));
    CHECK(SDL_SetJoystickVirtualButton(a.stick,SDL_GAMEPAD_BUTTON_DPAD_DOWN,false));
    Update();auto p=input::Poll(0);CHECK(!p.analog[0]&&!(p.buttons&2)&&input::Poll(1).analog[1]==255);
    a.Detach();Sample(0,-22000);
    input::Rumble(0,9000,0);CHECK(!b.rumble);
    a.Attach("Pad A",17000,SDL_GAMEPAD_BUTTON_SOUTH);Sample(17000,-22000);
    b.Detach();Sample(17000,0);
    input::Rumble(1,9000,0);CHECK(!a.rumble);
    b.Attach("Pad B",-19000,SDL_GAMEPAD_BUTTON_EAST);Sample(17000,-19000);
    input::Rumble(1,10000,0);CHECK(b.rumble==10000&&!a.rumble);
    trial_coop::Reset();Sample(17000,-19000);
    for(int first:{-1,0,1})for(int second:{-1,0,1})if(first!=second){
        CHECK(trial_coop::Request(trial_coop::Character::TZero,trial_coop::Character::Avenger,trial_coop::Layout{first,second}));
        if(first==1||(first<0&&second==1))Sample(-19000,17000);
        else Sample(17000,-19000);
        trial_coop::SetActive(true);
        const int axis[]={0,17000,-19000};
        Sample(axis[first+1],axis[second+1]);
        a.rumble=b.rumble=0;
        input::Rumble(0,6300,0);input::Rumble(1,8300,0);
        CHECK(a.rumble==(first==0?6300:second==0?8300:0));
        CHECK(b.rumble==(first==1?6300:second==1?8300:0));
        input::Rumble(0,0,0);input::Rumble(1,0,0);
        trial_coop::Reset();
    }
    a.Detach();b.Detach();Sample(0,0);SDL_Quit();
    std::puts("PASS production SDL controller discovery, signed axes, buttons, release, mixed and dual co-op routing, rumble and reconnect");
}
