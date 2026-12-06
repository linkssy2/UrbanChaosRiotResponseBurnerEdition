#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <cstdio>
using std::isfinite;
static uint8_t ram[0x800000];
#define MEM8(a) (ram[uint32_t(a)])
#define MEM32(a) (*reinterpret_cast<uint32_t*>(ram+uint32_t(a)))
#define MEMF(a) (*reinterpret_cast<float*>(ram+uint32_t(a)))
static uint32_t menu_screen=0x601000,g_esp=0x700000,g_ebp,g_edi;
static int menu_seen,menu_render_count;
static bool settled=true,keyboard=true,focus=true,graphics=false,blocked=false,menu_mode=true,click_pending=false,release_keys[256]{};
static float click_x,click_y;
static std::mutex input_lock;
constexpr unsigned VK_LBUTTON=1;
namespace trial_coop {bool PauseBlocksKeyboard(){return blocked;}}
static bool xbox_KeyboardMode(){return keyboard;}
static bool focused(){return focus;}
static bool TrialGraphicsOpen(){return graphics;}
static bool hf_settled(){return settled;}
static bool menu_pointer_readable(uint32_t a,uint32_t n){return a>=0x10000&&uint64_t(a)+n<=sizeof ram;}
// PRODUCTION_FOOTER_CLICK
#include "xbe_online_menu_guest.inc"
static void Render(uint32_t label=0x485928,unsigned slot=1){
    MEM32(g_esp+0x10)=slot;MEM32(g_ebp+0x18+4*slot)=label;g_edi=label;
    MEMF(g_esp+0x80)=600;OnlineFooterBoundsBegin();
    MEMF(g_esp+0x80)=480;OnlineFooterBoundsEnd();
}
static bool Query(uint32_t caller=0x25733E,uint32_t action=0x16){MEM32(g_esp)=caller;MEM32(g_esp+4)=action;return OnlineFooterQuery();}
static void Enter(){MEM32(g_esp+8)=g_ebp;OnlineFooterEnter();}
int main(){
    MEM32(menu_screen)=0x600000;MEM32(0x600004)=0x256E80;g_ebp=0x602000;
    MEM32(0x509704)=0x603000;MEM8(0x60302C)=0;MEM32(0x603014)=0x604000;MEMF(0x604000)=20;
    OnlineFooterBegin();Enter();Render();
    OnlineFooterBegin();click_pending=true;click_x=550;click_y=433;Enter();
    assert(!click_pending&&Query()&&Query());assert(!Query(0x123456)&&!Query(0x25733E,0x17));
    keyboard=false;assert(!Query());keyboard=true;
    MEM32(g_ebp+0x44)=1;assert(!Query());MEM32(g_ebp+0x44)=0;
    MEM32(g_ebp+0x1C)=0;assert(!Query());MEM32(g_ebp+0x1C)=0x485928;
    settled=false;assert(!Query());settled=true;
    Render();OnlineFooterBegin();click_pending=true;click_x=200;Enter();assert(click_pending&&!Query());
    for(unsigned gate=0;gate<5;++gate){
        Render();OnlineFooterBegin();click_x=550;click_pending=true;
        keyboard=gate!=0;focus=gate!=1;graphics=gate==2;blocked=gate==3;release_keys[1]=gate==4;
        Enter();assert(click_pending&&!Query());
    }
    keyboard=focus=true;graphics=blocked=release_keys[1]=false;
    Render();menu_screen+=0x100;OnlineFooterBegin();assert(!Query());
    std::puts("PASS source-rendered online footer: actual host click consumption, matching label/action/caller, repeat queries, stale screen, transition and device/focus gates");
}
