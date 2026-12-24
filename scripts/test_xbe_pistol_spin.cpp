// Execute the retail detector with the production host sampler and guest seams.
#undef NDEBUG
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include "kernel/kernel.h"
namespace kernel {static std::array<uint8_t,0x800000> memory{};uint8_t* g_base=memory.data();}
using namespace kernel;
static std::recursive_mutex input_lock;
static bool keyboard=true,focus=true,gameplay=true,menu_mode=false,ui=false,button=false,coop=false;
static bool second_button=false,controller_button=false,mixed_input=false;static unsigned second_mode=0;
static unsigned mode=0,spins=0;static uint64_t now=100;
static unsigned presentation=0;
static unsigned TrialCoopPresentation(){return presentation;}
static long spin_dx=0,spin_dy=0;static bool spin_button_held[2]={true,true},spin_button=false;
static float spin_x=0,spin_y=0;static uint64_t spin_tick=0;
static int last_pad[4]{};
static bool focused(){return focus;}static bool TrialGraphicsOpen(){return ui;}
static int xbox_KeyboardMode(){return keyboard;}static uint64_t GetTickCount64(){return now;}
namespace trial_coop {
bool pair=false,swapped=false;
bool Active(){return coop;}
bool Keyboard(unsigned player){return !pair&&player==unsigned(swapped);}
}
namespace trial_controls {
unsigned SpinMode(unsigned p){return p&&!trial_coop::Keyboard(p)?second_mode:mode;}
bool MixedInput(){return mixed_input;}
bool SpinButtonDown(bool keys,int,unsigned p){return p?second_button:(keys?button:controller_button);}
}
static uint32_t TrialCoopPlayer(unsigned slot){return coop&&slot==1?0x600000:0;}
static bool wheel_blocked[2]{};
static bool WeaponWheelBlocks(unsigned slot){return slot<2&&wheel_blocked[slot];}
// PRODUCTION_HOST_SAMPLE
static bool menu_pointer_readable(uint32_t a,uint32_t n){return a>=0x10000&&uint64_t(a)+n<=memory.size();}
static bool MouseObject(uint32_t a){return menu_pointer_readable(a,0x694)&&G<uint32_t>(a+0x368)==0;}
#define g_esi ctx.esi
#define g_esp ctx.esp
#define MEMF(a) G<float>(a)
#define MEM32(a) G<uint32_t>(a)
static int TrialGuestHook(X86Context& ctx,uint8_t*,unsigned op){int result=0;switch(op){
// PRODUCTION_GUEST_SAMPLE
}return result;}
static float pad_x=0,pad_y=0;
static bool blocked=false,pistol=true;
[[noreturn]] void x86_trap(X86Context&,uint32_t,const char*){std::abort();}
void x86_icall(X86Context& c,uint8_t*,uint32_t address){
    if(address==0xf0001){const unsigned action=R32(c.esp+8);x87_push(c,action==3?pad_x:pad_y);c.esp+=16;return;}
    assert(address==0xf0002);c.eax=blocked;c.esp+=4;
}
X86_FUNC(sub_0004A840){ctx.eax=0x610000;ctx.esp+=4;}
X86_FUNC(sub_000643E0){ctx.eax=0x620000;ctx.esp+=4;}
X86_FUNC(sub_00043150){ctx.eax=pistol;ctx.esp+=4;}
X86_FUNC(sub_000BFE00){assert(R32(ctx.esp+4)==2&&R32(ctx.esp+8)==0);++spins;ctx.esp+=12;}
X86_FUNC(sub_0005E660){x87_push(ctx,std::remainder(double(G<float>(ctx.esp+8))-G<float>(ctx.esp+4),6.283185307179586));ctx.esp+=4;}
// ORIGINAL_SPIN_DETECTOR
static constexpr uint32_t player=0x600000,stack=0x700000;
static void reset(){
    memory.fill(0);W32(0x51c4dc,0x630000);W32(0x630000,0x630100);W32(0x630108,0xf0001);
    W32(0x610000,0x610100);W32(0x610120,0xf0002);G<uint8_t>(0x620034)=1;
    G<float>(0x44e548)=.9f;G<float>(0x4583dc)=12.566370964f;
    mode=0;keyboard=focus=gameplay=true;menu_mode=ui=button=blocked=false;pistol=true;
    spin_dx=spin_dy=0;spin_tick=0;spin_button_held[0]=spin_button_held[1]=true;spins=0;pad_x=pad_y=0;
    trial_coop::pair=trial_coop::swapped=coop=second_button=controller_button=mixed_input=false;second_mode=presentation=0;
    wheel_blocked[0]=wheel_blocked[1]=false;
}
static void tick(){
    now+=8;X86Context c{};c.ecx=player;c.esp=stack;c.esi=0x12345678;c.ebx=0x87654321;
    W32(stack,0xabcdef01);__imp__sub_000C64D0(c,g_base);
    assert(c.esp==stack+4&&c.esi==0x12345678&&c.ebx==0x87654321);
}
static void CheckMixedInputSpin(){
    // Device presentation must not exclude either source when mixed input is On.
    for(bool mouse:{true,false})for(int direction:{-1,1}){
        reset();mixed_input=true;keyboard=!mouse;
        for(unsigned i=0;i<67;++i){
            const double angle=direction*i*6.283185307179586/32;
            if(mouse){spin_dx=long(std::cos(angle)*1000);spin_dy=long(-std::sin(angle)*1000);}
            else{pad_x=float(std::cos(angle));pad_y=float(std::sin(angle));}
            tick();if(i<=32)assert(!G<uint8_t>(0x51bdf4));
        }
        assert(G<uint8_t>(0x51bdf4)&&spins>0);
    }
    for(bool mixed:{false,true})for(bool owner:{false,true})for(bool keys:{false,true}){
        reset();mixed_input=mixed;keyboard=owner;mode=1;tick();
        bool& source=keys?button:controller_button;source=true;tick();
        const unsigned expected=mixed||owner==keys?1:0;
        assert(spins==expected);tick();assert(spins==expected);
        source=false;tick();source=true;tick();assert(spins==2*expected);
    }
    // The two bindings form one held action, not two retriggering buttons.
    reset();mixed_input=true;keyboard=false;mode=1;tick();button=true;tick();assert(spins==1);
    controller_button=true;tick();assert(spins==1);button=false;tick();assert(spins==1);
    controller_button=false;tick();controller_button=true;tick();assert(spins==2);

    reset();mixed_input=true;keyboard=false;float x=0,y=0;
    spin_dx=3;spin_dy=-4;
    assert(TrialSpinSample(&x,&y,0)==1&&std::abs(x-.6f)<1e-6f&&std::abs(y-.8f)<1e-6f);
    assert(!spin_dx&&!spin_dy);
    now+=80;assert(TrialSpinSample(&x,&y,0)==1&&std::abs(x-.6f)<1e-6f);
    ++now;assert(TrialSpinSample(&x,&y,0)==0); // Expired mouse yields to the native stick.
    keyboard=true;assert(TrialSpinSample(&x,&y,0)==0); // Even with keyboard presentation.
    mixed_input=false;assert(TrialSpinSample(&x,&y,0)==1&&x==0&&y==0);
    keyboard=false;spin_dx=5;spin_dy=6;
    assert(TrialSpinSample(&x,&y,0)==0&&spin_dx==5&&spin_dy==6); // Default-Off behavior.
    for(unsigned guard=0;guard<4;++guard){
        reset();mixed_input=true;keyboard=false;
        if(guard==0)focus=false;if(guard==1)gameplay=false;
        if(guard==2)menu_mode=true;if(guard==3)ui=true;
        assert(TrialSpinSample(&x,&y,0)==1&&x==0&&y==0); // No native fallback through a guard.
    }
    // Co-op retains device ownership even if the saved mixed-input option is On.
    reset();coop=mixed_input=true;keyboard=false;spin_dx=3;spin_dy=-4;
    assert(TrialSpinSample(&x,&y,1)==0&&spin_dx==3&&spin_dy==-4);
    assert(TrialSpinSample(&x,&y,0)==1&&!spin_dx&&!spin_dy);
    reset();coop=mixed_input=true;keyboard=false;mode=second_mode=1;
    assert(TrialSpinSample(&x,&y,0)==1);controller_button=true;
    assert(TrialSpinSample(&x,&y,0)==1);button=true;
    assert(TrialSpinSample(&x,&y,0)==2);
    assert(TrialSpinSample(&x,&y,1)==1);second_button=true;
    assert(TrialSpinSample(&x,&y,1)==2&&TrialSpinSample(&x,&y,1)==1);
    reset();coop=trial_coop::pair=true;
    assert(TrialSpinSample(&x,&y,0)==0&&TrialSpinSample(&x,&y,1)==0);
    mode=second_mode=1;button=true;
    assert(TrialSpinSample(&x,&y,0)==1&&TrialSpinSample(&x,&y,1)==1);
    controller_button=true;
    assert(TrialSpinSample(&x,&y,0)==2&&TrialSpinSample(&x,&y,1)==1);
    second_button=true;
    assert(TrialSpinSample(&x,&y,0)==1&&TrialSpinSample(&x,&y,1)==2);
    reset();coop=trial_coop::swapped=true;spin_dx=3;spin_dy=-4;
    assert(TrialSpinSample(&x,&y,0)==0&&spin_dx==3&&spin_dy==-4);
    assert(TrialSpinSample(&x,&y,1)==1&&!spin_dx&&!spin_dy&&std::abs(x-.6f)<1e-6f);
    mode=1;button=true;
    assert(TrialSpinSample(&x,&y,0)==1&&TrialSpinSample(&x,&y,1)==2);
    controller_button=true;
    assert(TrialSpinSample(&x,&y,0)==2&&TrialSpinSample(&x,&y,1)==1);
    reset();
    std::puts("mixed-input spin: both gestures/bindings, ownership, hold edges, mouse expiry, gates and co-op isolation passed");
}
static void CheckWeaponWheelSpin(){
    for(unsigned slot=0;slot<2;++slot){
        reset();coop=true;W32(player+0x368,slot);mode=second_mode=1;tick();
        bool& source=slot?second_button:button;
        wheel_blocked[slot]=true;source=true;spin_dx=123;spin_dy=-456;spin_tick=now;
        tick();assert(!spins&&!G<uint8_t>(0x51bdf4));
        if(slot)assert(spin_dx==123&&spin_dy==-456&&spin_tick);
        else assert(!spin_dx&&!spin_dy&&!spin_tick);
        wheel_blocked[slot]=false;tick();assert(!spins&&!G<uint8_t>(0x51bdf4));
        source=false;tick();source=true;tick();assert(spins==1&&G<uint8_t>(0x51bdf4));

        // Wheel ownership must override native stick fallback and discard mouse
        // gestures, while leaving the other local player's input independent.
        reset();coop=true;W32(player+0x368,slot);wheel_blocked[slot]=true;
        for(unsigned i=0;i<67;++i){
            const double angle=i*6.283185307179586/32;
            if(slot){pad_x=float(std::cos(angle));pad_y=float(std::sin(angle));}
            else{spin_dx=long(std::cos(angle)*1000);spin_dy=long(-std::sin(angle)*1000);}
            tick();assert(!spins&&!G<uint8_t>(0x51bdf4));
        }
        wheel_blocked[slot]=false;pad_x=pad_y=0;tick();
        assert(!spins&&!G<uint8_t>(0x51bdf4));

        reset();coop=true;W32(player+0x368,slot);mode=second_mode=1;tick();
        wheel_blocked[1-slot]=true;(slot?second_button:button)=true;tick();
        assert(spins==1&&G<uint8_t>(0x51bdf4));
    }
    std::puts("weapon-wheel spin: both players blocked, no delayed button/gesture, fresh release and ownership isolation passed");
}
int main(){
    for(bool mouse:{true,false})for(int direction:{-1,1}){
        reset();keyboard=mouse;
        for(unsigned i=0;i<67;++i){
            const double angle=direction*i*6.283185307179586/32;
            if(mouse){spin_dx=long(std::cos(angle)*1000);spin_dy=long(-std::sin(angle)*1000);}
            else{pad_x=float(std::cos(angle));pad_y=float(std::sin(angle));}
            tick();if(i<=32)assert(!G<uint8_t>(0x51bdf4));
        }
        assert(G<uint8_t>(0x51bdf4)&&spins>0);
    }
    reset();mode=1;tick();button=true;tick();assert(spins==1&&G<uint8_t>(0x51bdf4));
    tick();assert(spins==1);button=false;tick();button=true;tick();assert(spins==2);
    for(unsigned guard=0;guard<5;++guard){
        reset();mode=1;tick();button=true;
        if(guard==0)blocked=true;if(guard==1)G<uint8_t>(player+0x2ac)=1;
        if(guard==2)W32(player+0x4fc,0xffffffff);if(guard==3)menu_mode=true;if(guard==4)focus=false;
        tick();assert(spins==0&&!G<uint8_t>(0x51bdf4));
    }
    reset();mode=1;tick();pistol=false;button=true;tick();assert(!spins&&G<uint8_t>(0x51bdf4));
    reset();mode=1;tick();G<uint8_t>(0x620034)=0;button=true;tick();assert(!G<uint8_t>(0x51bdf4));
    // In local co-op the keyboard remains active for player one while player
    // two uses a controller. Its retail stick gesture must not consume player
    // one's queued mouse sample or inherit the assignable PC spin button.
    for(int direction:{-1,1}){
        reset();coop=true;W32(player+0x368,1);mode=1;button=true;
        spin_dx=123;spin_dy=-456;spin_button_held[0]=false;
        tick();assert(!spins&&!G<uint8_t>(0x51bdf4));
        for(unsigned i=0;i<67;++i){
            const double angle=direction*i*6.283185307179586/32;
            pad_x=float(std::cos(angle));pad_y=float(std::sin(angle));tick();
            assert(spin_dx==123&&spin_dy==-456&&!spin_button_held[0]);
        }
        assert(G<uint8_t>(0x51bdf4)&&spins>0);
    }
    reset();coop=true;W32(player+0x368,1);second_mode=1;tick();
    second_button=true;tick();assert(spins==1&&G<uint8_t>(0x51bdf4));
    tick();assert(spins==1);second_button=false;tick();second_button=true;tick();assert(spins==2);
    reset();coop=true;W32(player+0x368,1);second_mode=1;tick();presentation=2;
    second_button=true;tick();assert(!spins&&!G<uint8_t>(0x51bdf4));
    presentation=1;tick();assert(!spins&&!G<uint8_t>(0x51bdf4));
    second_button=false;tick();second_button=true;tick();assert(spins==1&&G<uint8_t>(0x51bdf4));
    reset();coop=true;W32(player+0x368,1);presentation=2;
    for(unsigned i=0;i<67;++i){
        const double angle=i*6.283185307179586/32;
        pad_x=float(std::cos(angle));pad_y=float(std::sin(angle));tick();
    }
    assert(!spins&&!G<uint8_t>(0x51bdf4)); // Raw stick samples cannot bypass the cinematic gate.
    reset();coop=true;keyboard=false;spin_dx=500;spin_dy=100;tick();
    assert(spin_dx==0&&spin_dy==0); // P2 input-device activity cannot disable P1's mouse gesture.
    CheckMixedInputSpin();
    CheckWeaponWheelSpin();
    std::puts("pistol spin: retail two-circle detector, both devices/directions, button edges, gameplay gates and original reward passed");
}
