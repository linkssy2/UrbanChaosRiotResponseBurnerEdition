// Offline UI contract: actual production frame drawing and ImGui input, with
// original user fonts. No window, GPU, guest VM, save file, or game launch.
#define NOMINMAX
#include <windows.h>
#include "imgui.h"
#include "imgui_internal.h"
#include "kernel/disc.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <stdexcept>
#include <vector>
#include "xbe_graphics_settings.h"
#include "xbe_controls.h"
#include "xbe_language.h"
#include "xbe_controls_capture.h"
#include "xbe_health_packs.h"
#include "xbe_coop_interactions.h"
#include "xbe_coop_preview.h"
#include "xbe_coop_pause.h"
#include "xbe_cheats.h"
#include "xbe_audio_output.h"
#include "xbe_pc_prompts.h"
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)

uint64_t TrialGuidePictureTexture(const uint8_t*,size_t,uint64_t){return 0;}
uint64_t TrialRollCallMenuTexture(const uint8_t* pixels,size_t bytes,uint64_t revision){
    return pixels&&bytes==1024*1024*4&&revision?1:0;
}

struct HitRecord {std::string name;ImGuiID id;ImVec2 a,b;};
static std::vector<HitRecord> hits;
static std::vector<std::string> menu_text;
static void RecordMenuText(const char* text){menu_text.emplace_back(text);}
struct TextBounds {std::string text,window;ImVec2 anchor,minimum,maximum,first_uv;};
static std::vector<TextBounds> text_bounds;
static void RecordMenuTextBounds(const char* text,ImVec2 anchor,const ImDrawList* draw,int first){
    if(first==draw->VtxBuffer.Size)return;
    TextBounds bounds{text,ImGui::GetCurrentWindow()->Name,anchor,draw->VtxBuffer[first].pos,draw->VtxBuffer[first].pos,draw->VtxBuffer[first].uv};
    for(int i=first+1;i<draw->VtxBuffer.Size;++i){
        const auto p=draw->VtxBuffer[i].pos;
        bounds.minimum.x=std::min(bounds.minimum.x,p.x);bounds.minimum.y=std::min(bounds.minimum.y,p.y);
        bounds.maximum.x=std::max(bounds.maximum.x,p.x);bounds.maximum.y=std::max(bounds.maximum.y,p.y);
    }
    text_bounds.push_back(std::move(bounds));
}
static std::vector<ImVec2> selections;
static void RecordMenuSelection(ImVec2 p){selections.push_back(p);}
struct ReviveRecord {unsigned slot,source;std::string binding,label;};
static std::vector<ReviveRecord> revive_records;
struct CountdownRecord {unsigned slot,seconds;ImVec2 center;std::string label;ImU32 number_color;};
static std::vector<CountdownRecord> countdown_records;
static unsigned revive_seconds[2]{};
unsigned TrialCoopReviveSeconds(unsigned slot){return slot<2?revive_seconds[slot]:0;}
static void RecordReviveCountdown(unsigned slot,unsigned seconds,ImVec2 center,const char* label){
    // Observe the foreground glyphs actually emitted by Center, not its requested color.
    const auto* draw=ImGui::GetWindowDrawList();CHECK(!draw->VtxBuffer.empty());
    countdown_records.push_back({slot,seconds,center,label,draw->VtxBuffer.back().col});
}
struct PreviewRecord {unsigned character;ImVec2 minimum,maximum;double elapsed;};
static std::vector<PreviewRecord> preview_records;
static unsigned preview_initializations=0,preview_finalizations=0;
namespace trial_coop_preview {
bool Initialize(ImFontAtlas*,const std::filesystem::path&){++preview_initializations;return false;}
bool Finalize(){++preview_finalizations;return false;}
bool Draw(unsigned character,ImVec2 minimum,ImVec2 maximum,double elapsed){
    preview_records.push_back({character,minimum,maximum,elapsed});return true;
}
void Reset(){}
}
static void RecordRevivePrompt(unsigned slot,unsigned source,const char* binding,const char* label){
    revive_records.push_back({slot,source,binding,label});
}
static unsigned input_changes=0,applied=0,frames=0;
static app::Mode output{640,480};
static trial_graphics::Draft live;
static unsigned second_fov=53,second_weapon_fov=100;
static std::array<uint32_t,4> second_colors{};
static unsigned sample_support=2|(1u<<2)|(1u<<4);
static bool fail_apply=false;
static unsigned controls_applied=0;
static unsigned coop_presentation=0;
unsigned TrialCoopPresentation(){return coop_presentation;}
static TrialHealthPackStatus health_status[2]{};
TrialHealthPackStatus TrialHealthPackSnapshot(unsigned slot){return slot<2?health_status[slot]:TrialHealthPackStatus{};}
static TrialCoopInteractionStatus conversation_status[2]{};
TrialCoopInteractionStatus TrialCoopInteractionSnapshot(unsigned slot){return slot<2?conversation_status[slot]:TrialCoopInteractionStatus{};}
static unsigned quit_posts=0;
static bool fail_quit_post=false;
static BOOL WINAPI RecordQuitRequest(HWND window,UINT message,WPARAM wp,LPARAM lp){
    CHECK(window==nullptr&&message==WM_CLOSE&&wp==0&&lp==0);
    if(fail_quit_post)return FALSE;
    ++quit_posts;return TRUE;
}
static void RecordMenuHit(const char* name,ImVec2 p,ImVec2 size){
    hits.push_back({name,ImGui::GetID(name),p,{p.x+size.x,p.y+size.y}});
}
bool TrialShowFps=true;
static float movie_progress=0;
float TrialIntroProgress(){return movie_progress;}
bool TrialIntroPlaying(){return movie_progress>0;}
static int keyboard_mode=1;
int xbox_KeyboardMode(){const int owner=trial_coop::PauseOwner();return owner<0?keyboard_mode:trial_coop::Keyboard(unsigned(owner));}
void TrialGraphicsInputChanged(){++input_changes;}
namespace app {
void* Window(){return nullptr;}
Mode Output(){return output;}
static unsigned audio_saves=0;
static bool fail_save=false;
std::recursive_mutex& UiLock(){static std::recursive_mutex lock;return lock;}
void Save(){if(fail_save)throw std::runtime_error("save failed");++audio_saves;}
}
namespace trial_graphics {
static float aspect_override=0;
float AspectRatio(){return aspect_override?aspect_override:float(output.width)/output.height;}
bool Widescreen(){return AspectRatio()>1.5f;}
uint32_t ReticleScale(){return live.reticle_scale;}
uint32_t ReticleColor(unsigned player,unsigned state){return player==0&&state<4?live.reticle_colors[state]:0;}
Draft Snapshot(){return live;}
Draft Snapshot(unsigned player){CHECK(player<2);auto result=live;if(player){result.fov=second_fov;result.weapon_fov=second_weapon_fov;result.reticle_colors=second_colors;}return result;}
bool Apply(const Draft& next,std::string& status){
    if(fail_apply){status="Could not save settings.";return false;}
    live=next;++applied;status="Changes applied and saved.";return true;
}
bool Apply(const Draft& next,std::string& status,unsigned player){
    CHECK(player<2);const auto first=live;
    if(!Apply(next,status))return false;
    if(player){second_fov=next.fov;second_weapon_fov=next.weapon_fov;second_colors=next.reticle_colors;live.fov=first.fov;live.weapon_fov=first.weapon_fov;live.reticle_colors=first.reticle_colors;}
    return true;
}
bool ScalePending(){return false;}
bool textures_available=true;
bool WorldTexturesAvailable(){return textures_available;}
bool HdUi(){return live.hd_ui;}
bool MsaaSupported(uint32_t samples){return samples<32&&(sample_support&(1u<<samples));}
}
namespace trial_language {
bool SpanishAvailable(){return false;}
bool SpanishVoicesAvailable(){return false;}
static std::vector<Choice> choices;
const std::vector<Choice>& Choices(){
    if(choices.empty())for(uint32_t i=0;i<Count;++i)choices.push_back({i,Names[i]});
    return choices;
}
static uint32_t selected=0,active=0;static unsigned saves=0;
uint32_t Active(){return active;}
uint32_t Snapshot(){return selected;}
bool PendingRestart(){return selected!=active;}
bool Apply(uint32_t value,std::string& status){
    CHECK(value<Count||value==1133320416);if(fail_apply){status="Could not save language.";return false;}
    selected=value;++saves;status.clear();return true;
}
}
namespace trial_cheats {
static State state{1,0,true,false};static unsigned requests=0;
State Snapshot(){return state;}
bool Toggle(unsigned index,const State& expected){
    CHECK(index<Count&&expected.valid&&!expected.pending);
    ++requests;state.enabled^=1u<<index;return true;
}
}
namespace trial_controls {
static Draft live_controls;
static Draft second_controls;
static CaptureGate capture;
static CaptureGate second_capture;
Draft Defaults(){
    Draft result;const unsigned first[25]={'R','X','C','V','T','E',VK_LCONTROL,VK_LBUTTON,VK_RETURN,VK_BACK,VK_SHIFT,VK_RBUTTON,
        VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT,'A','D','W','S','J','L','I','K',VK_MBUTTON};
    for(unsigned i=0;i<25;++i)result.keyboard[i][0]=first[i];result.keyboard[0][1]='F';
    result.previous_firearm[0]=257;
    result.health_pack[0][0]='H';
    result.heal_partner[0]='U';
    result.wheel_binding[0][0]=VK_TAB;result.melee_wheel_binding[0][0]='G';
    for(unsigned i=0;i<24;++i)result.controller[i][0]=i+1;
    return result;
}
Draft Snapshot(unsigned player){CHECK(player<2);return player?second_controls:live_controls;}
bool Apply(const Draft& next,std::string& status,unsigned player){
    CHECK(player<2);
    if(fail_apply){status="Could not save controls.";return false;}
    (player?second_controls:live_controls)=next;++controls_applied;status="Controls applied and saved.";return true;
}
void BeginCapture(unsigned device,unsigned player){CHECK(player<2);(player?second_capture:capture).Begin(device);}
void CancelCapture(unsigned player){CHECK(player<2);(player?second_capture:capture).Cancel();}
unsigned TakeCapture(unsigned player){CHECK(player<2);return (player?second_capture:capture).Take();}
bool CaptureWaiting(unsigned player){CHECK(player<2);return (player?second_capture:capture).active;}
}
const char* xbox_KeyboardSourceName(unsigned source){
    static char text[64];if(!source)return "Unbound";
    if(source==VK_MBUTTON)return "Mouse Middle";if(source==256)return "Wheel Up";if(source==257)return "Wheel Down";
    if(source>='A'&&source<='Z'){text[0]=char(source);text[1]=0;return text;}
    std::snprintf(text,sizeof(text),"Key %u",source);return text;
}
const char* xbox_ControllerSourceName(unsigned source){
    static char text[64];if(!source)return "Unbound";std::snprintf(text,sizeof(text),"Button %u",source);return text;
}
namespace kernel {
const Disc* MountedDisc(){return nullptr;}
const Disc::Entry* Disc::Find(std::string_view)const{return nullptr;}
bool Disc::Load(std::string_view,std::vector<uint8_t>&)const{return false;}
}

#define PostMessageW RecordQuitRequest
#define TrialFrontendPad ProductionFrontendPad
void TrialWeaponWheelUi(){}
// PRODUCTION_MENU_UI
#undef TrialFrontendPad
#undef PostMessageW

void TrialFrontendPad(uint32_t buttons,uint8_t confirm,uint8_t back,int16_t x,int16_t y){
    static uc_pc_prompts::MenuControllerActivity activity;
    struct Pad {uint32_t buttons;uint8_t analog[8];int16_t lx,ly,rx,ry;} pad{buttons,{confirm,back},x,y,0,0};
    if(activity.Sample(true,pad)&&!TrialCoopMenuOpen()&&trial_coop::PauseOwner()<0)keyboard_mode=0;
    ProductionFrontendPad(buttons,confirm,back,x,y);
}
static void DrawFrame(){
    unsigned profile_values[7];std::memcpy(profile_values,profile_live,sizeof(profile_values));
    TrialControlsProfile(profile_values,context.kind==3);
    hits.clear();menu_text.clear();text_bounds.clear();selections.clear();revive_records.clear();countdown_records.clear();preview_records.clear();auto& io=ImGui::GetIO();io.DisplaySize={float(output.width),float(output.height)};io.DeltaTime=1.f/60;
    ImGui::NewFrame();TrialGraphicsUi();ImGui::Render();++frames;
    for(size_t i=0;i<hits.size();++i){
        const auto& h=hits[i];CHECK(h.a.x>=0&&h.a.y>=0&&h.b.x<=output.width+.1f&&h.b.y<=output.height+.1f);
        CHECK(h.b.x>h.a.x&&h.b.y>h.a.y);
        for(size_t j=0;j<i;++j)CHECK(h.id!=hits[j].id);
    }
    const auto* data=ImGui::GetDrawData();CHECK(data&&data->Valid);
    for(const auto* list:data->CmdLists)for(const auto& v:list->VtxBuffer){
        CHECK(std::isfinite(v.pos.x)&&std::isfinite(v.pos.y)&&std::isfinite(v.uv.x)&&std::isfinite(v.uv.y));
        CHECK(v.pos.x>=-2&&v.pos.x<=output.width+2&&v.pos.y>=-2&&v.pos.y<=output.height+2);
    }
}
static void Settle(){DrawFrame();DrawFrame();DrawFrame();}
static void Drain(){UcHybridFrontendAction a{};while(TrialFrontendTakeAction(a)){};}
static UcHybridFrontendAction Take(){UcHybridFrontendAction a{};CHECK(TrialFrontendTakeAction(a));return a;}
static void CheckEmptyAction(unsigned caller){
    UcHybridFrontendAction a{};if(!TrialFrontendTakeAction(a))return;
    std::fprintf(stderr,"unexpected action at caller %u: kind=%u index=%u row=%08x frame=%u size=%ux%u\n",
        caller,a.kind,a.index,a.row,frames,output.width,output.height);CHECK(false);
}
#define EmptyAction() CheckEmptyAction(__LINE__)
static TrialFrontendNameActionData TakeName(){TrialFrontendNameActionData a{};CHECK(TrialFrontendTakeName(a));return a;}
static void EmptyName(){TrialFrontendNameActionData a{};CHECK(!TrialFrontendTakeName(a));}
static void Type(const char* text){keyboard_mode=1;ImGui::GetIO().AddInputCharactersUTF8(text);DrawFrame();}
static void Move(float x,float y){
    const auto previous=ImGui::GetIO().MousePos;
    if(previous.x!=x||previous.y!=y)keyboard_mode=1;
    ImGui::GetIO().AddMousePosEvent(x,y);DrawFrame();
}
static void ClickPoint(float x,float y,bool settle=true){
    Move(x,y);keyboard_mode=1;ImGui::GetIO().AddMouseButtonEvent(0,true);DrawFrame();
    ImGui::GetIO().AddMouseButtonEvent(0,false);DrawFrame();if(settle)Settle();
}
static void Click(unsigned index,bool settle=true){
    if(PanelOpen()&&settings_page==0&&!reticle_page&&!confirm_back&&index>=23&&index<=25){
        CHECK(hits.size()>=3);index=unsigned(hits.size())-3+(index-23);
    }
    CHECK(index<hits.size());auto r=hits[index];ClickPoint((r.a.x+r.b.x)*.5f,(r.a.y+r.b.y)*.5f,settle);
}
static bool KeyEvent(ImGuiKey key,bool down,bool repeat=false){
    // Match WndProc: fresh activity claims ownership before ImGui queues it.
    if(down&&!repeat)keyboard_mode=1;
    ImGui::GetIO().AddKeyEvent(key,down);
    const unsigned vk=key==ImGuiKey_Enter?VK_RETURN:key==ImGuiKey_Space?VK_SPACE:0;
    return vk&&TrialGraphicsMessage(down?WM_KEYDOWN:WM_KEYUP,vk,repeat?intptr_t(1ull<<30):0);
}
static void Key(ImGuiKey key){
    KeyEvent(key,true);DrawFrame();KeyEvent(key,false);DrawFrame();
}
static void RightClick(){
    keyboard_mode=1;ImGui::GetIO().AddMouseButtonEvent(1,true);DrawFrame();
    ImGui::GetIO().AddMouseButtonEvent(1,false);DrawFrame();Settle();
}
static TrialFrontendFrame MakeList(unsigned kind){
    static uint64_t next=0;TrialFrontendFrame f{};f.list_kind=kind;f.row_top=390;
    auto& s=f.source;s.epoch=++next;s.owner=0x2000+kind*0x100;s.screen=0x1000+kind*0x100;
    s.kind=UC_HF_LIST;s.count=kind==2?5:kind==3||kind==7?3:4;s.selected=0;
    if(kind==2||kind==7)s.source_kind=0x80000010u;
    const char* main[] ={"Single player","Multiplayer","Options","Credits"};
    const char* pause[]={"Return to game","Restart mission","Options","Objectives","Quit"};
    const char* options[]={"Controls","Audio","Back"};
    const char* failed[]={"Continue from last checkpoint","Restart mission","Quit"};
    for(unsigned i=0;i<s.count;++i){
        s.rows[i].enabled=1;s.rows[i].row=0x3000+i*0x100;s.rows[i].actions=UC_HF_ROW_ACTIVATE;
        std::snprintf(f.labels[i],sizeof(f.labels[i]),"%s",kind==2?pause[i]:kind==3?options[i]:kind==7?failed[i]:main[i]);
    }
    if(kind==3)std::strcpy(s.rows[0].label,"NewFrontEnd-ControllerOptions-1");
    return f;
}
static void Publish(const TrialFrontendFrame& f){
    if(f.list_kind==1)trial_cheats::state.pause_epoch=f.source.epoch;
    TrialGraphicsMenuContext(0x800,f.source.screen,f.source.owner,f.list_kind);TrialFrontendPublish(f);Settle();Drain();
}
static void CheckMenuDeviceHandoff(){
    const auto previous_output=output;const bool available=trial_coop::Available();
    trial_coop::Reset();trial_coop::SetAvailable(false);output={640,480};keyboard_mode=1;
    Close();auto main=MakeList(1);Publish(main);
    const auto first=hits[0];const float x=(first.a.x+first.b.x)*.5f,y=(first.a.y+first.b.y)*.5f;
    Move(x,y);Drain();
    TrialFrontendPad(0,0,0,0,0);DrawFrame();TrialFrontendPad(2,0,0,0,0);DrawFrame();
    auto action=Take();CHECK(action.kind==UC_HF_SELECT&&action.index==1&&!xbox_KeyboardMode());
    CHECK(selections.size()==1&&std::abs(selections[0].y-(hits[1].a.y+2))<.01f);
    // An unmoved pointer over the previous row cannot leave a second highlight.
    Move(x,y);CHECK(!xbox_KeyboardMode()&&selections.size()==1);EmptyAction();
    Move(x+1,y);action=Take();CHECK(xbox_KeyboardMode()&&action.kind==UC_HF_SELECT&&action.index==0);
    TrialFrontendPad(2,0,0,0,0);DrawFrame();CHECK(xbox_KeyboardMode());EmptyAction();

    // Input queued by the old owner must expire before the next UI frame.
    TrialFrontendPad(0,0,0,0,0);DrawFrame();TrialFrontendPad(0,255,0,0,0);
    CHECK(!xbox_KeyboardMode()&&(frontend_events.load()&4));
    Move(0,0);CHECK(xbox_KeyboardMode()&&!frontend_events.load());EmptyAction();
    TrialFrontendPad(0,0,0,0,0);DrawFrame();
    CHECK(KeyEvent(ImGuiKey_Enter,true));CHECK(KeyEvent(ImGuiKey_Enter,false));
    CHECK(native_confirm_generation.load()!=0);
    TrialFrontendPad(16,0,0,0,0);CHECK(!xbox_KeyboardMode());DrawFrame();
    CHECK(!native_confirm_generation.load());EmptyAction();
    TrialFrontendPad(0,0,0,0,0);Settle();EmptyAction();
    TrialFrontendPublish({});trial_coop::SetAvailable(available);keyboard_mode=1;output=previous_output;
    Settle();
    std::puts("PASS menu device handoff: one highlight, actual pointer takeover, held pad ignored and stale queued events revoked");
}
static void CheckNativeConfirmTransitions(){
    auto main=MakeList(1),levels=MakeList(1);
    levels.list_kind=0;levels.source.kind=UC_HF_LEVELS;
    levels.source.owner+=0x1000;levels.source.screen+=0x1000;
    auto transition=main;transition.source.source_kind|=UC_HF_TRANSITION;
    auto no_action=[](){for(unsigned i=0;i<8;++i){DrawFrame();EmptyAction();}};

    Publish(main);Move(0,0);Drain();
    // Both taps arrive before the first render. ImGui intentionally retains
    // their down/up/down/up sequence, but native confirm coalesces this page.
    CHECK(KeyEvent(ImGuiKey_Enter,true));CHECK(KeyEvent(ImGuiKey_Enter,false));
    CHECK(KeyEvent(ImGuiKey_Enter,true));CHECK(KeyEvent(ImGuiKey_Enter,false));
    DrawFrame();auto action=Take();
    CHECK(action.kind==UC_HF_ACTIVATE&&action.owner==main.source.owner);
    TrialFrontendPublish(transition);
    TrialGraphicsMenuContext(0x800,levels.source.screen,levels.source.owner,0);
    TrialFrontendPublish(levels);no_action();
    Key(ImGuiKey_Enter);action=Take();
    CHECK(action.kind==UC_HF_ACTIVATE&&action.owner==levels.source.owner);no_action();

    // A native transition must consume confirms before the original keyboard
    // adapter can retain them, even though no interactive overlay is open.
    TrialFrontendPublish(transition);CHECK(!TrialGraphicsOpen());
    CHECK(KeyEvent(ImGuiKey_Enter,true));CHECK(KeyEvent(ImGuiKey_Enter,false));
    CHECK(KeyEvent(ImGuiKey_Space,true));CHECK(KeyEvent(ImGuiKey_Space,false));
    TrialFrontendPublish(levels);no_action();
    Key(ImGuiKey_Space);action=Take();CHECK(action.kind==UC_HF_ACTIVATE);no_action();

    // A queued edge is invalid after replacement, and repeats/focus loss do
    // not create a fresh activation. No global ImGui key queue is cleared.
    Publish(main);CHECK(KeyEvent(ImGuiKey_Enter,true));CHECK(KeyEvent(ImGuiKey_Enter,false));
    TrialFrontendPublish(levels);no_action();
    KeyEvent(ImGuiKey_Enter,true,true);DrawFrame();EmptyAction();
    KeyEvent(ImGuiKey_Enter,false);no_action();
    KeyEvent(ImGuiKey_Enter,true);TrialGraphicsMessage(WM_KILLFOCUS,0,0);
    DrawFrame();EmptyAction();KeyEvent(ImGuiKey_Enter,false);no_action();

    // Rebinding still receives Enter as a binding candidate, not a menu
    // activation. Original/title screens remain available to the guest path.
    trial_controls::BeginCapture(0);CHECK(KeyEvent(ImGuiKey_Enter,true));
    CHECK(native_confirm_generation.load()==0);
    trial_controls::capture.Sample(0,0,true);
    trial_controls::capture.Sample(VK_RETURN,0,true);
    CHECK(trial_controls::TakeCapture()==VK_RETURN);
    KeyEvent(ImGuiKey_Enter,false);trial_controls::CancelCapture();no_action();
    TrialFrontendPublish({});
    CHECK(!KeyEvent(ImGuiKey_Enter,true));CHECK(!KeyEvent(ImGuiKey_Enter,false));
    Publish(levels);no_action();
}
static void GraphicsWheel(float amount){
    const auto frame=trial_graphics::ViewBounds(float(output.width),float(output.height),true);
    Move(frame.x+frame.width*610/640,frame.y+frame.height*200/480);
    keyboard_mode=1;ImGui::GetIO().AddMouseWheelEvent(0,amount);Settle();
}
static const HitRecord* FindGraphicsHit(unsigned index){
    const auto* window=ImGui::FindWindowByName("Burner graphics");CHECK(window);
    const int row=int(index);
    const auto id=ImHashStr("setting",0,ImHashData(&row,sizeof(row),window->ID));
    for(const auto& hit:hits)if(hit.id==id||(index==19&&hit.name=="HD textures unavailable"))return &hit;
    return nullptr;
}
static HitRecord GraphicsHit(unsigned index){
    CHECK(index<23);
    for(unsigned attempt=0;attempt<8;++attempt){
        if(const auto* hit=FindGraphicsHit(index))return *hit;
        GraphicsWheel(attempt==0?100.f:-1.f);
    }
    CHECK(false);return {};
}
static void CheckGraphicsHits(){
    CHECK(hits.size()>5&&hits.size()<26);
    CHECK(std::find(menu_text.begin(),menu_text.end(),trial_language::Ui("Lighting resolution"))==menu_text.end());
    CHECK(std::find(menu_text.begin(),menu_text.end(),trial_language::Ui("Half light shading where supported; depth stays full resolution."))==menu_text.end());
    for(size_t i=hits.size()-3;i<hits.size();++i)CHECK(hits[i].name=="row");
    const auto frame=trial_graphics::ViewBounds(float(output.width),float(output.height),true);
    std::vector<HitRecord> rows;
    for(const auto& hit:hits)if(hit.name=="setting"||hit.name=="HD textures unavailable"){
        CHECK(hit.a.y>=frame.y+78*frame.height/480-.1f);
        CHECK(hit.b.y<=frame.y+358*frame.height/480+.1f);rows.push_back(hit);
    }
    std::sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){return a.a.y<b.a.y;});
    for(size_t i=1;i<rows.size();++i)CHECK(rows[i-1].b.y<=rows[i].a.y+.1f);
}
static void CheckGraphicsScrolling(){
    GraphicsWheel(100);CheckGraphicsHits();
    CHECK(FindGraphicsHit(0)&&FindGraphicsHit(20)&&!FindGraphicsHit(15));
    const auto apply=hits[hits.size()-3];
    for(unsigned i=0;i<4;++i){
        const auto found=std::find_if(hits.begin(),hits.end(),[](const auto& hit){return hit.name=="graphics scroll down";});
        CHECK(found!=hits.end());const auto hit=*found;
        ClickPoint((hit.a.x+hit.b.x)*.5f,(hit.a.y+hit.b.y)*.5f);
    }
    CheckGraphicsHits();CHECK(!FindGraphicsHit(0)&&FindGraphicsHit(15)&&FindGraphicsHit(12)&&FindGraphicsHit(17));
    const auto& after=hits[hits.size()-3];
    CHECK(apply.id==after.id&&apply.a.x==after.a.x&&apply.a.y==after.a.y&&apply.b.x==after.b.x&&apply.b.y==after.b.y);
    for(unsigned row=0;row<23;++row){GraphicsHit(row);CheckGraphicsHits();}
    GraphicsWheel(100);CHECK(FindGraphicsHit(0)&&!FindGraphicsHit(17));
    // Keyboard focus reveals later groups; returning from the footer wraps to Display.
    const auto first=GraphicsHit(0);ClickPoint(first.a.x+2,first.a.y+2);Move(0,0);
    const unsigned order[]={0,1,2,5,6,7,20,3,4,9,8,21,22,10,19,13,14,15,18,12,16,17,11};
    for(unsigned i=1;i<std::size(order);++i){
        Key(ImGuiKey_DownArrow);const auto* hit=FindGraphicsHit(order[i]);
        CHECK(hit&&selections.size()==1&&std::abs(selections[0].y-hit->a.y)<.01f);
    }
    for(unsigned i=0;i<4;++i)Key(ImGuiKey_DownArrow);
    CHECK(FindGraphicsHit(0)&&!FindGraphicsHit(17));
}
static void OpenGraphics(const TrialFrontendFrame& f){
    CHECK(f.list_kind==3);
    Publish(f);CHECK(hits.size()==f.source.count+3);
    if(keyboard_mode)for(unsigned i=0;i<hits.size();++i){
        CHECK(hits[i].a.x==48.f*output.width/640.f);
        CHECK(hits[i].b.x==432.f*output.width/640.f);
        if(i)CHECK(hits[i].a.y>=hits[i-1].b.y-.1f);
    }
    Click(f.source.count);CHECK(PanelOpen());CheckGraphicsHits();
}
static void ChangeSetting(unsigned index){
    CHECK(reticle_page?(index<5&&hits.size()==6):index<23);
    auto r=reticle_page?hits[index]:GraphicsHit(index);
    // Click the actual row's right-arrow side, using recorded production bounds.
    ClickPoint(r.b.x-15*float(output.width)/640,(r.a.y+r.b.y)*.5f);
}
static void CheckStrip(unsigned count){
    CHECK(hits.size()==count);
    for(unsigned i=0;i<count;++i){
        CHECK(hits[i].name=="row");
        CHECK(hits[i].b.y-hits[i].a.y+.01f>=26*output.height/480.f);
        if(i){
            if(hits[i].a.y==hits[0].a.y)CHECK(hits[i-1].b.x<=hits[i].a.x+.1f);
            else {CHECK(hits[i].a.x==hits[0].a.x);CHECK(hits[i-1].b.y<=hits[i].a.y+.1f);}
        }
    }
    CHECK(hits.front().a.x>=17*output.width/640.f);
    CHECK(hits.back().b.x<=623*output.width/640.f);
}
static void CheckPanelShade(unsigned alpha){
    const float sx=output.width/640.f,sy=output.height/480.f;
    bool found=false;
    for(const auto* list:ImGui::GetDrawData()->CmdLists)for(int i=0;i+3<list->VtxBuffer.Size;++i){
        const auto* v=&list->VtxBuffer[i];
        if(std::abs(v[0].pos.x-3*sx)<.01f&&std::abs(v[0].pos.y-73*sy)<.01f&&
           std::abs(v[2].pos.x-637*sx)<.01f&&std::abs(v[2].pos.y-379*sy)<.01f){
            for(unsigned j=0;j<4;++j)CHECK(v[j].col==IM_COL32(0,0,0,alpha));
            found=true;
        }
    }
    CHECK(found==(alpha!=0));
}
static void CheckHealthPackIcons(const ImGuiWindow* hud,bool split){
    unsigned icons=0,slot=0,expected=0;
    for(unsigned i=0;i<(split?2u:1u);++i)expected+=health_status[i].visible&&health_status[i].opacity>0;
    const auto bounds=trial_graphics::ViewBounds(float(output.width),float(output.height));
    const float sx=bounds.width/640.f,sy=bounds.height/480.f;
    for(int i=0;i+3<hud->DrawList->VtxBuffer.Size;++i){
        const auto* v=&hud->DrawList->VtxBuffer[i];
        if((v[0].col&~IM_COL32_A_MASK)!=IM_COL32(38,102,49,0))continue;
        while(slot<(split?2u:1u)&&(!health_status[slot].visible||health_status[slot].opacity<=0))++slot;
        CHECK(slot<(split?2u:1u));
        const unsigned alpha=unsigned(health_status[slot].opacity*255.f+.5f);
        CHECK(v[0].col==IM_COL32(38,102,49,alpha));
        const float raw_end=(split?74.f:106.f)+health_status[slot].bar_extent;
        const float bar_right=raw_end*trial_graphics::HudScale()-.5f;
        CHECK(std::abs(v[0].pos.x-bounds.x-bar_right*sx-6*sy)<.01f);
        CHECK(std::abs(v[0].pos.y-bounds.y-(split?14.f+slot*240.f:38.f)*sy)<.01f);
        CHECK(std::abs(v[2].pos.x-v[0].pos.x-16*sy)<.01f);
        CHECK(std::abs(v[2].pos.y-v[0].pos.y-16*sy)<.01f);
        CHECK(i+11<hud->DrawList->VtxBuffer.Size);
        // Icon and text share the owner's native HUD fade; the partner is independent.
        for(unsigned stroke=1;stroke<=2;++stroke){
            const auto* p=v+stroke*4;
            for(unsigned j=0;j<4;++j)CHECK(p[j].col==IM_COL32(255,255,255,alpha));
            CHECK(std::abs((p[0].pos.x+p[2].pos.x)-(v[0].pos.x+v[2].pos.x))<.01f);
            CHECK(std::abs((p[0].pos.y+p[2].pos.y)-(v[0].pos.y+v[2].pos.y))<.01f);
            CHECK(std::abs(p[2].pos.x-p[0].pos.x-16*sy*(stroke==1?.2f:.6f))<.01f);
            CHECK(std::abs(p[2].pos.y-p[0].pos.y-16*sy*(stroke==1?.6f:.2f))<.01f);
        }
        i+=11;
        unsigned text_vertices=0,shadow_vertices=0;
        for(int j=i+1;j<hud->DrawList->VtxBuffer.Size;++j){
            const auto& p=hud->DrawList->VtxBuffer[j];
            if(p.pos.x<=v[2].pos.x||p.pos.x>v[2].pos.x+100*sx||p.pos.y<v[0].pos.y||p.pos.y>v[2].pos.y+3*sy)continue;
            const auto rgb=p.col&~IM_COL32_A_MASK;
            if(rgb==((health_status[slot].count?white:muted)&~IM_COL32_A_MASK)){
                const unsigned opacity=p.col>>IM_COL32_A_SHIFT;
                CHECK(opacity==alpha||opacity==0); // Keycap/arrow antialias fringes are transparent.
                text_vertices+=opacity!=0;
            }
            if(rgb==0){CHECK((p.col>>IM_COL32_A_SHIFT)==(210*alpha+127)/255);++shadow_vertices;}
        }
        CHECK(text_vertices&&shadow_vertices);
        ++icons;++slot;
    }
    CHECK(icons==expected);
}
static void CheckHealthPackHud(){
    const bool previous_hd=live.hd_ui;
    const float previous_aspect=trial_graphics::aspect_override;
    TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);
    for(const auto size:{app::Mode{640,480},app::Mode{1280,800},app::Mode{1920,1080},app::Mode{2560,1440},app::Mode{2560,1600},app::Mode{3440,1440},app::Mode{5120,1440}})for(float aspect:{4.f/3.f,16.f/10.f,16.f/9.f,21.f/9.f,32.f/9.f}){
        trial_graphics::aspect_override=aspect;
        output=size;trial_coop::SetActive(true);coop_presentation=1;
        health_status[0]={1,3,true,false};health_status[1]={2,3,true,true};
        DrawFrame();const auto* hud=ImGui::FindWindowByName("Stored health packs");
        CHECK(hud&&hud->Active&&(hud->Flags&ImGuiWindowFlags_NoInputs)==ImGuiWindowFlags_NoInputs&&hits.empty());
        const auto bounds=trial_graphics::ViewBounds(float(size.width),float(size.height));
        const float sx=bounds.width/640.f,sy=bounds.height/480.f;
        CheckHealthPackIcons(hud,true);
        health_status[0].count=0;DrawFrame();CheckHealthPackIcons(hud,true);
        health_status[0].count=1;
        for(bool hd:{false,true}){live.hd_ui=hd;DrawFrame();CheckHealthPackIcons(hud,true);}
        for(unsigned speaker=0;speaker<2;++speaker)for(float opacity:{1.f,.75f,.5f,.25f,0.f,.25f,.5f,.75f,1.f}){
            health_status[speaker].opacity=opacity;DrawFrame();CheckHealthPackIcons(hud,true);
        }
        for(unsigned extent:{120u,140u,160u,180u}){
            health_status[0].bar_extent=extent;health_status[1].bar_extent=300-extent;
            DrawFrame();CheckHealthPackIcons(hud,true);
        }
        for(unsigned speaker=0;speaker<2;++speaker)for(bool waiting:{false,true}){
            conversation_status[speaker]={!waiting,waiting};
            DrawFrame();unsigned prompts=0;
            for(int i=0;i+3<hud->DrawList->VtxBuffer.Size;++i){
                const auto* v=&hud->DrawList->VtxBuffer[i];
                if(v[0].col==IM_COL32(0,0,0,115)&&std::abs(v[0].pos.x-bounds.x-400*sx)<.01f&&std::abs(v[2].pos.x-bounds.x-616*sx)<.01f){
                    CHECK(std::abs(v[0].pos.y-bounds.y-(215+240*speaker)*sy)<.01f);
                    CHECK(std::abs(v[2].pos.y-bounds.y-(234+240*speaker)*sy)<.01f);++prompts;
                }
            }
            CHECK(prompts==1&&hits.empty());conversation_status[speaker]={};
        }
        conversation_status[1]={true,false};
        coop_presentation=2;DrawFrame();CHECK(!hud->Active); // shared cutscene has neither HUD nor divider
        coop_presentation=1;movie_progress=.5f;DrawFrame();CHECK(!hud->Active);movie_progress=0;
        Publish(MakeList(2));CHECK(!hud->Active); // global pause owns the screen
        TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);
        conversation_status[0]=conversation_status[1]={};
        coop_presentation=0;trial_coop::SetActive(false);DrawFrame();CheckHealthPackIcons(hud,false);
        for(unsigned extent:{120u,140u,160u,180u}){
            health_status[0].bar_extent=extent;DrawFrame();CheckHealthPackIcons(hud,false);
        }
        for(float opacity:{1.f,.5f,0.f,.5f,1.f}){
            health_status[0].opacity=opacity;DrawFrame();CheckHealthPackIcons(hud,false);
        }
        // Original Controller Info has a screen identity but no replacement rows.
        for(int player:{-1,0,1})for(int device:{0,1}){
            trial_coop::SetActive(player>=0);trial_coop::ResetPauseOwner();keyboard_mode=device;
            coop_presentation=player>=0?1:0;
            if(player>=0){trial_coop::pause_state.Sample(false,false);
                trial_coop::pause_state.Sample(player==0,player==1);trial_coop::pause_state.Consume(true);trial_coop::pause_state.Enter();}
            TrialFrontendFrame info{};info.source.screen=0x601000;info.source.epoch=1;
            for(unsigned state:{0u,0x80000000u,unsigned(UC_HF_TRANSITION),0x80000000u|UC_HF_TRANSITION}){
                info.source.source_kind=state;info.source.screen=state&UC_HF_TRANSITION?0:0x601000;
                TrialFrontendPublish(info);DrawFrame();
                CHECK(!hud->Active&&hits.empty()&&revive_records.empty()&&countdown_records.empty());
            }
            trial_coop::ResetPauseOwner();TrialFrontendPublish({});DrawFrame();
            CHECK(hud->Active);CheckHealthPackIcons(hud,player>=0);
        }
        keyboard_mode=1;
    }
    health_status[0]=health_status[1]={};coop_presentation=0;trial_coop::Reset();live.hd_ui=previous_hd;trial_graphics::aspect_override=previous_aspect;DrawFrame();
    std::puts("PASS health HUD: hidden on original screens/transitions for single-player and both co-op owners, restored on return to gameplay");
}
static unsigned HealthSymbol(unsigned slot,const float (&uv)[4]){
    const auto* hud=ImGui::FindWindowByName("Stored health packs");CHECK(hud&&hud->Active);
    const float sy=output.height/480.f,top=(trial_coop::Active()?14.f+slot*240.f:38.f)*sy;
    unsigned count=0;
    for(int i=0;i+3<hud->DrawList->VtxBuffer.Size;++i){
        const auto* v=&hud->DrawList->VtxBuffer[i];
        if(v[0].pos.y<top-2*sy||v[0].pos.y>top+18*sy)continue;
        if(v[0].uv.x==uv[0]&&v[0].uv.y==uv[1]&&v[2].uv.x==uv[2]&&v[2].uv.y==uv[3])++count;
    }
    return count;
}
static unsigned HealthGlyph(unsigned slot,unsigned code){
    const auto* font=TrialFrontendFontForUi(body_font);
    const auto* glyph=font->FindGlyphNoFallback(ImWchar(code));CHECK(glyph);
    const float uv[]={glyph->U0,glyph->V0,glyph->U1,glyph->V1};return HealthSymbol(slot,uv);
}
static void CheckHealthBindingSymbols(){
    const auto first=trial_controls::live_controls,second=trial_controls::second_controls;
    const bool previous_hd=live.hd_ui;const int previous_keyboard=keyboard_mode;
    TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}})for(bool hd:{false,true}){
        output=size;live.hd_ui=hd;keyboard_mode=1;trial_coop::SetActive(true);coop_presentation=1;
        health_status[0]=health_status[1]={1,3,true,false};
        trial_controls::live_controls.health_pack[0][0]='H';trial_controls::live_controls.health_pack[0][1]=0;
        trial_controls::second_controls.health_pack[1][0]=trial_controls::second_controls.health_pack[1][1]=0;
        float pad[4],a[4];CHECK(TrialMenuIconUV(0x103,pad)&&TrialMenuIconUV(0x101,a));
        DrawFrame();CHECK(HealthGlyph(0,'H')==2&&!HealthGlyph(1,'H'));
        CHECK(!HealthSymbol(0,pad)&&HealthSymbol(1,pad)==1&&HealthGlyph(1,0xd7)==2);
        CHECK(!HealthGlyph(0,'[')&&!HealthGlyph(1,'['));
        // Secondary slots and rebinding change only the owning player's icon.
        trial_controls::live_controls.health_pack[0][0]=0;trial_controls::live_controls.health_pack[0][1]='T';
        DrawFrame();CHECK(HealthGlyph(0,'T')==2&&!HealthGlyph(0,'H')&&HealthSymbol(1,pad)==1);
        trial_controls::second_controls.health_pack[1][0]=1;
        DrawFrame();CHECK(HealthSymbol(1,a)==1&&!HealthSymbol(1,pad)&&!HealthGlyph(1,0xd7));
        // Wheel Down (257) overlaps the menu A-icon code, but is a PC binding.
        trial_controls::live_controls.health_pack[0][1]=257;
        DrawFrame();CHECK(!HealthSymbol(0,a)&&HealthGlyph(0,'W')==2);
        trial_controls::live_controls.health_pack[0][1]=VK_RBUTTON;
        float mouse[4];CHECK(TrialMenuIconUV(VK_RBUTTON,mouse));
        DrawFrame();CHECK(HealthSymbol(0,mouse)==1&&!HealthSymbol(1,mouse));
        trial_controls::live_controls.health_pack[0][1]=0;
        DrawFrame();CHECK(HealthGlyph(0,'U')==2&&!HealthSymbol(0,mouse));
        trial_controls::live_controls.health_pack[0][0]='H';
        trial_coop::SetActive(false);coop_presentation=0;DrawFrame();CHECK(HealthGlyph(0,'H')==2);
        keyboard_mode=0;trial_controls::live_controls.health_pack[1][0]=14;trial_controls::live_controls.health_pack[1][1]=0;
        DrawFrame();CHECK(HealthSymbol(0,pad)==1&&HealthGlyph(0,0xd7)==2&&!HealthGlyph(0,'H'));
    }
    trial_controls::live_controls=first;trial_controls::second_controls=second;
    health_status[0]=health_status[1]={};trial_coop::Reset();coop_presentation=0;live.hd_ui=previous_hd;keyboard_mode=previous_keyboard;DrawFrame();
    std::puts("PASS health binding glyphs: per-owner keycaps, D-pad down x2, rebinding, mouse/wheel, unbound, SP/co-op, original/HD at three sizes");
}
static bool IsReviveAura(ImU32 color){
    return (color&IM_COL32(255,255,255,0))==IM_COL32(150,12,8,0);
}
static void CheckNoReviveCountdown(){
    CHECK(countdown_records.empty());
    // Inspect only the current frame, not a stale buffer retained by a hidden window.
    for(const auto* list:ImGui::GetDrawData()->CmdLists)for(const auto& v:list->VtxBuffer)CHECK(!IsReviveAura(v.col));
}
static unsigned CheckReviveDraw(unsigned slot,unsigned seconds){
    CHECK(countdown_records.size()==1&&hits.empty());
    const auto& r=countdown_records[0];
    CHECK(r.slot==slot&&r.seconds==seconds&&r.label=="Revive time remaining");
    CHECK(std::abs(r.center.x-output.width*.5f)<.01f);
    CHECK(std::abs(r.center.y-output.height*(slot?.75f:.25f))<.01f);
    const auto* hud=ImGui::FindWindowByName("Stored health packs");CHECK(hud&&hud->Active);
    const float sx=output.width/640.f,sy=output.height/480.f,top=slot*240.f;
    unsigned panels=0,edges=0,edge_alpha=0;
    const ImVec4 bounds[]={{0,top,48,top+240},{592,top,640,top+240},
        {0,top,640,top+32},{0,top+208,640,top+240}};
    const bool outer[4][4]={{true,false,false,true},{false,true,true,false},
        {true,true,false,false},{false,false,true,true}};
    for(int i=0;i+3<hud->DrawList->VtxBuffer.Size;++i){
        const auto* v=&hud->DrawList->VtxBuffer[i];
        if(IsReviveAura(v[0].col)){
            CHECK(edges<4);const auto& b=bounds[edges];
            CHECK(std::abs(v[0].pos.x-b.x*sx)<.01f&&std::abs(v[0].pos.y-b.y*sy)<.01f);
            CHECK(std::abs(v[2].pos.x-b.z*sx)<.01f&&std::abs(v[2].pos.y-b.w*sy)<.01f);
            for(unsigned j=0;j<4;++j){
                CHECK(IsReviveAura(v[j].col));const unsigned alpha=v[j].col>>IM_COL32_A_SHIFT;
                if(outer[edges][j]){
                    CHECK(alpha>0&&alpha<=104);if(!edge_alpha)edge_alpha=alpha;CHECK(alpha==edge_alpha);
                }else CHECK(!alpha);
            }
            // No aura geometry covers the central scene, including the countdown panel.
            CHECK(b.z<=48||b.x>=592||b.w<=top+32||b.y>=top+208);
            ++edges;i+=3;
        }else if(v[0].col==IM_COL32(0,0,0,145)){
            CHECK(v[0].pos.y>=output.height*slot*.5f&&v[2].pos.y<=output.height*(slot+1)*.5f);
            CHECK(std::abs((v[0].pos.x+v[2].pos.x)*.5f-output.width*.5f)<.01f);
            ++panels;i+=3;
        }
    }
    CHECK(edges==4&&panels==1);
    unsigned aura_indices=0;
    for(const auto& cmd:hud->DrawList->CmdBuffer)for(unsigned i=0;i<cmd.ElemCount;++i){
        const auto& v=hud->DrawList->VtxBuffer[cmd.VtxOffset+hud->DrawList->IdxBuffer[cmd.IdxOffset+i]];
        if(!IsReviveAura(v.col))continue;
        CHECK(std::abs(cmd.ClipRect.x)<.01f&&std::abs(cmd.ClipRect.z-output.width)<.01f);
        CHECK(std::abs(cmd.ClipRect.y-top*sy)<.01f&&std::abs(cmd.ClipRect.w-(top+240)*sy)<.01f);
        CHECK(v.pos.y>=cmd.ClipRect.y&&v.pos.y<=cmd.ClipRect.w);++aura_indices;
    }
    CHECK(aura_indices==24); // Four gradient quads, no full-screen tint or partner overlay.
    if(seconds>3)CHECK(r.number_color==white);
    else{
        const ImVec4 color=ImGui::ColorConvertU32ToFloat4(r.number_color);
        CHECK(color.x>=215.f/255&&color.x>color.y*2&&color.y>color.z&&color.w>=225.f/255);
    }
    return edge_alpha;
}
static void CheckReviveCountdown(){
    const auto previous_output=output;const bool previous_hd=live.hd_ui;
    TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);
    trial_coop::SetActive(true);coop_presentation=1;
    // The dead player's native health HUD may be absent; the timer is independent.
    health_status[0]=health_status[1]={};
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}})for(bool hd:{false,true}){
        output=size;live.hd_ui=hd;
        for(unsigned slot=0;slot<2;++slot)for(unsigned seconds:{10u,9u,3u,1u}){
            revive_seconds[slot]=seconds;
            unsigned min_edge=255,max_edge=0,min_number=255,max_number=0,min_red=255,max_red=0;
            // Observe a full real ImGui-time pulse without changing the remaining seconds.
            for(unsigned tick=0;tick<61;++tick){
                DrawFrame();const unsigned edge=CheckReviveDraw(slot,seconds);
                min_edge=std::min(min_edge,edge);max_edge=std::max(max_edge,edge);
                const unsigned number_alpha=countdown_records[0].number_color>>IM_COL32_A_SHIFT;
                min_number=std::min(min_number,number_alpha);max_number=std::max(max_number,number_alpha);
                const unsigned red=(countdown_records[0].number_color>>IM_COL32_R_SHIFT)&255;
                min_red=std::min(min_red,red);max_red=std::max(max_red,red);
            }
            CHECK(max_edge-min_edge>=38);
            if(seconds<=3)CHECK(max_number-min_number>=28&&max_red-min_red>=38);
            else CHECK(min_number==255&&max_number==255);
            revive_seconds[slot]=0;DrawFrame();CheckNoReviveCountdown(); // Revive/expiry clears in this frame.
        }
        revive_seconds[1]=10;coop_presentation=2;DrawFrame();CheckNoReviveCountdown();
        coop_presentation=1;movie_progress=.5f;DrawFrame();CheckNoReviveCountdown();movie_progress=0;
        Publish(MakeList(2));CheckNoReviveCountdown();
        TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);
        coop_presentation=0;DrawFrame();CheckNoReviveCountdown();coop_presentation=1;
        revive_seconds[1]=0;
    }
    trial_language::active=4;revive_seconds[0]=10;DrawFrame();
    CHECK(countdown_records.size()==1&&countdown_records[0].label=="Tiempo restante para reanimar");
    revive_seconds[0]=11;DrawFrame();CheckNoReviveCountdown();
    revive_seconds[0]=0;trial_language::active=0;coop_presentation=0;trial_coop::Reset();
    output=previous_output;live.hd_ui=previous_hd;DrawFrame();
}
static void CheckRevivePrompts(){
    const auto previous_output=output;
    const auto p0=trial_controls::live_controls,p1=trial_controls::second_controls;
    TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);
    trial_coop::SetActive(true);coop_presentation=1;
    trial_controls::live_controls.health_pack[0][0]='H';
    trial_controls::live_controls.health_pack[0][1]=0;
    trial_controls::second_controls.health_pack[1][0]=0;
    trial_controls::second_controls.health_pack[1][1]=4;
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}}){
        output=size;health_status[0]=health_status[1]={1,3,true,false};DrawFrame();
        CHECK(revive_records.empty()&&!revive_slide[0]&&!revive_slide[1]);
        for(unsigned slot=0;slot<2;++slot){
            health_status[slot].can_revive=true;DrawFrame();
            CHECK(revive_records.size()==1&&revive_records[0].slot==slot);
            CHECK(revive_records[0].source==(slot?4u:unsigned('H')));
            CHECK(revive_records[0].binding==(slot?trial_controller::Label(4):xbox_KeyboardSourceName('H')));
            CHECK(revive_records[0].label=="Revive Partner");
            CHECK(revive_slide[slot]>0&&revive_slide[slot]<1&&!revive_slide[1-slot]);
            const auto* hud=ImGui::FindWindowByName("Stored health packs");
            float initial_x=-1,final_x=-1;
            for(unsigned step=0;step<14;++step){
                DrawFrame();unsigned strips=0;
                for(int i=0;i+3<hud->DrawList->VtxBuffer.Size;++i){
                    const auto* v=&hud->DrawList->VtxBuffer[i];
                    if(v[0].col!=IM_COL32(0,0,0,145))continue;
                    const float x=v[0].pos.x*640/size.width,y=v[0].pos.y*480/size.height;
                    CHECK(std::abs(y-(178+240*slot))<.01f);
                    CHECK(std::abs(v[2].pos.y*480/size.height-(206+240*slot))<.01f);
                    if(!step)initial_x=x;final_x=x;++strips;i+=3;
                }
                CHECK(strips==1&&hits.empty());
            }
            CHECK(initial_x>final_x&&std::abs(final_x-20)<.01f&&revive_slide[slot]==1);
            health_status[slot].can_revive=false;DrawFrame();CHECK(revive_records.empty()&&!revive_slide[slot]);
            health_status[slot].can_heal_partner=true;DrawFrame();CHECK(revive_records.empty()&&!revive_slide[slot]);
            health_status[slot].can_heal_partner=false;
        }
        health_status[0].can_revive=health_status[1].can_revive=true;DrawFrame();CHECK(revive_records.size()==2);
        health_status[1].visible=false;DrawFrame();CHECK(revive_records.size()==1&&!revive_slide[1]);
        trial_controls::live_controls.health_pack[0][0]=0;DrawFrame();
        CHECK(revive_records.size()==1&&revive_records[0].source==0&&revive_records[0].label=="Revive Partner");
        trial_controls::live_controls.health_pack[0][0]='T';DrawFrame();
        CHECK(revive_records.size()==1&&revive_records[0].source=='T'&&revive_records[0].binding==xbox_KeyboardSourceName('T'));
        trial_controls::live_controls.health_pack[0][0]='H';
        health_status[0].visible=false;health_status[1].visible=true;
        trial_controls::second_controls.health_pack[1][1]=0;DrawFrame();CHECK(revive_records.size()==1&&revive_records[0].slot==1&&revive_records[0].source==14&&revive_records[0].binding=="Hold Down");
        trial_controls::second_controls.health_pack[1][1]=5;DrawFrame();CHECK(revive_records.size()==1&&revive_records[0].source==5&&revive_records[0].binding==trial_controller::Label(5));
        trial_controls::second_controls.health_pack[1][1]=4;
        coop_presentation=2;DrawFrame();CHECK(revive_records.empty()&&!revive_slide[0]&&!revive_slide[1]);coop_presentation=1;
        movie_progress=.5f;DrawFrame();CHECK(revive_records.empty()&&!revive_slide[0]);movie_progress=0;
        Publish(MakeList(2));CHECK(revive_records.empty()&&!revive_slide[0]);
        TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);
    }
    health_status[0]={1,3,true,true};health_status[1]={};trial_language::active=4;DrawFrame();
    CHECK(revive_records.size()==1&&revive_records[0].label=="Reanimar compa\xc3\xb1" "ero");
    trial_language::active=0;health_status[0]=health_status[1]={};coop_presentation=0;trial_coop::Reset();
    trial_controls::live_controls=p0;trial_controls::second_controls=p1;output=previous_output;DrawFrame();
}
static void CheckCoopDivider(){
    const auto old_output=output;
    const app::Mode sizes[]={{640,480},{1920,1080},{2560,1440},{1281,721}};
    const float expected_top[]={240,539,719,360};
    const float expected_bottom[]={243,546,728,365};
    for(unsigned index=0;index<4;++index){
        const auto size=sizes[index];
        output=size;auto& io=ImGui::GetIO();io.DisplaySize={float(size.width),float(size.height)};io.DeltaTime=1.f/60;
        ImGui::NewFrame();auto* view=ImGui::GetMainViewport();const auto old_pos=view->Pos;
        view->Pos={17,23};auto* foreground=ImGui::GetForegroundDrawList();
        // A prior narrow clip must not clip either end of the separator.
        foreground->PushClipRect({117,123},{217,223},false);
        DrawCoopDivider(view);foreground->PopClipRect();
        CHECK(foreground->VtxBuffer.Size==4);
        const auto* v=foreground->VtxBuffer.Data;
        CHECK(v[0].pos.x==17&&v[0].pos.y==23+expected_top[index]);
        CHECK(v[2].pos.x==17+size.width&&v[2].pos.y==23+expected_bottom[index]);
        for(unsigned i=0;i<4;++i)CHECK(v[i].col==IM_COL32(0,0,0,255));
        bool full_clip=false;
        for(const auto& cmd:foreground->CmdBuffer)if(cmd.ElemCount){
            CHECK(cmd.ClipRect.x==17&&cmd.ClipRect.y==23);
            CHECK(cmd.ClipRect.z==17+size.width&&cmd.ClipRect.w==23+size.height);full_clip=true;
        }
        CHECK(full_clip);view->Pos=old_pos;ImGui::Render();
    }
    output=old_output;
}
static void CheckOnlineHub(){
    auto f=MakeList(0);auto& s=f.source;s.count=8;
    const char* names[]={"XBoxTRC-QuickGame-1","XBoxTRC-FindGame-1","NewFrontEnd-HostGame-10","NewFrontEnd-Friends-1"};
    const uint32_t callbacks[]={0x2561D0,0x2560D0,0x255C40,0x254ED0};
    for(unsigned i=0;i<4;++i){std::strcpy(s.rows[i].label,names[i]);s.rows[i].callback=callbacks[i];s.rows[i].table=0x487608;}
    trial_online_game_ready=true;TrialFrontendPublish(f);CHECK(TrialOnlineHubActions()==15);
    for(unsigned i=0;i<4;++i){
        TrialOnlineGuideSetOpen(true);CHECK(TrialOnlineHubAction(i)&&!TrialOnlineGuideOpen());
        UcHybridFrontendAction action{};CHECK(TrialFrontendTakeAction(action));
        CHECK(action.kind==UC_HF_ACTIVATE&&action.index==i&&action.epoch==s.epoch&&action.row==s.rows[i].row);
    }
    s.rows[1].enabled=0;TrialFrontendPublish(f);CHECK(TrialOnlineHubActions()==13&&!TrialOnlineHubAction(1));
    CHECK(TrialOnlineHubAction(2));++s.epoch;TrialFrontendPublish(f);UcHybridFrontendAction stale{};CHECK(!TrialFrontendTakeAction(stale));
    s.rows[0].callback=0;TrialFrontendPublish(f);CHECK(!TrialOnlineHubActions()&&!TrialOnlineHubAction(3));
    s.rows[0].callback=callbacks[0];s.source_kind|=UC_HF_TRANSITION;TrialFrontendPublish(f);CHECK(!TrialOnlineHubActions());
    for(const auto pair:{std::pair{0x277220u,0x27A0F0u},std::pair{0x277240u,0x27A110u},std::pair{0x277280u,0x27A150u}}){
        f=MakeList(0);s.count=4;s.selected=0;s.source_kind=0;
        std::strcpy(s.rows[1].label,"NewFrontEnd-Friends-1");s.rows[1].callback=pair.first;s.rows[1].table=0x487608;
        std::strcpy(s.rows[2].label,"NewFrontEnd-Recent-1");s.rows[2].callback=pair.second;s.rows[2].table=0x487608;
        TrialFrontendPublish(f);CHECK(TrialOnlineHubActions()==8&&!TrialOnlineHubAction(2));
        CHECK(TrialOnlineHubAction(3));UcHybridFrontendAction a{};CHECK(TrialFrontendTakeAction(a)&&a.index==1&&a.row==s.rows[1].row);
        CHECK(TrialOnlineHubAction(3));++s.epoch;TrialFrontendPublish(f);CHECK(!TrialFrontendTakeAction(a));
        s.rows[1].enabled=0;TrialFrontendPublish(f);CHECK(!TrialOnlineHubActions()&&!TrialOnlineHubAction(3));
        s.rows[1].enabled=1;s.rows[2].callback=0;TrialFrontendPublish(f);CHECK(!TrialOnlineHubActions());
    }
    trial_online_game_ready=false;CHECK(!TrialOnlineHubAction(0));
}
static void CheckMultiplayerHdToggle(const TrialFrontendFrame& f,const char* label){
    // Inspect the glyph UVs emitted by the actual MenuCanvas::Text draw. Font
    // pointer selection alone would miss a page drawing through a stale atlas.
    const bool previous_hd=live.hd_ui;const auto original_hits=hits;
    const ImFont* retained_hd=nullptr;
    for(bool hd:{false,true,false,true}){
        live.hd_ui=hd;DrawFrame();
        const auto* font=TrialFrontendFontForUi(body_font);
        CHECK(font&&(hd?font!=body_font:font==body_font));
        if(hd){if(retained_hd)CHECK(font==retained_hd);else retained_hd=font;}
        const auto* glyph=font->FindGlyphNoFallback(ImWchar(uint8_t(*label)));CHECK(glyph);
        bool found=false;
        for(const auto& text:text_bounds)if(text.text==label){
            CHECK(text.first_uv.x==glyph->U0&&text.first_uv.y==glyph->V0);found=true;
        }
        CHECK(found&&hits.size()==original_hits.size());
        for(unsigned i=0;i<hits.size();++i){
            CHECK(hits[i].name==original_hits[i].name&&hits[i].a.x==original_hits[i].a.x&&hits[i].a.y==original_hits[i].a.y);
            CHECK(hits[i].b.x==original_hits[i].b.x&&hits[i].b.y==original_hits[i].b.y);
        }
        EmptyAction();
        // HD selects art, never the input owner or the controller layout.
        keyboard_mode=0;TrialFrontendPublish(f);DrawFrame();
        CHECK(!frontend_active&&!frontend_presentation.visible&&hits.empty());EmptyAction();
        keyboard_mode=1;Publish(f);CHECK(frontend_active&&frontend_presentation.visible);
    }
    live.hd_ui=previous_hd;DrawFrame();EmptyAction();
}
static void CheckMultiplayerHubs(){
    const auto old_output=output;
    const char* live_keys[]={"XBoxTRC-QuickGame-1","XBoxTRC-FindGame-1","NewFrontEnd-HostGame-10","NewFrontEnd-Friends-1",
        "NewFrontEnd-Recent-1","NewFrontEnd-Options-1","NewFrontEnd-Rankings-1","Sign Out"};
    const uint32_t live_callbacks[]={0x2561D0,0x2560D0,0x255C40,0x254ED0,0x254F20,0x255570,0x254F70,0x271A20};
    const char* link_keys[]={"NewFrontEnd-FindGame-1","NewFrontEnd-HostGame-10","NewFrontEnd-Options-1"};
    const uint32_t link_callbacks[]={0x2560D0,0x255C40,0x255570};
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}})
    for(unsigned kind:{8u,9u}){
        output=size;keyboard_mode=1;auto f=MakeList(kind);auto& s=f.source;s.count=kind==8?8:3;
        for(unsigned i=0;i<s.count;++i){
            auto& r=s.rows[i];r.row=0x3000+i*0x100;r.table=0x487608;r.enabled=1;r.actions=UC_HF_ROW_ACTIVATE;
            r.callback=kind==8?live_callbacks[i]:link_callbacks[i];
            std::strcpy(r.label,kind==8?live_keys[i]:link_keys[i]);std::snprintf(f.labels[i],sizeof f.labels[i],"Network row %u",i);
        }
        CHECK(TrialFrontendSupported(f));Publish(f);CHECK(hits.size()==s.count);CheckPanelShade(168);
        CheckMultiplayerHdToggle(f,f.labels[0]);
        CHECK(std::find(menu_text.begin(),menu_text.end(),"OPTIONS")==menu_text.end());
        for(unsigned i=0;i<s.count;++i){
            CHECK(hits[i].a.x==48.f*size.width/640.f&&hits[i].b.x==432.f*size.width/640.f);
            if(i)CHECK(hits[i].a.y>=hits[i-1].b.y-.01f);
            Click(i);const auto a=Take();CHECK(a.kind==UC_HF_ACTIVATE&&a.index==i&&a.row==s.rows[i].row);
        }
        RightClick();CHECK(Take().kind==UC_HF_BACK);
        Click(0);keyboard_mode=0;TrialFrontendPublish(f);DrawFrame();
        CHECK(!frontend_active&&!frontend_presentation.visible&&hits.empty());EmptyAction();
        keyboard_mode=1;Publish(f);Key(ImGuiKey_Enter);CHECK(Take().kind==UC_HF_ACTIVATE);
        auto invalid=f;invalid.source.rows[invalid.source.count-1].callback=0;
        CHECK(!TrialFrontendSupported(invalid));Publish(invalid);CHECK(hits.empty()&&!frontend_presentation.visible);
        s.rows[1].enabled=0;Publish(f);Click(1);EmptyAction();
        auto transition=f;transition.source.source_kind|=UC_HF_TRANSITION;
        TrialFrontendPublish(transition);DrawFrame();Key(ImGuiKey_Enter);EmptyAction();
    }
    output=old_output;TrialFrontendPublish({});Settle();Drain();
    std::puts("PASS multiplayer hubs: native mouse rows, original callback identity, disabled rows, transitions, original/HD glyph toggle and original controller handoff");
}
static void CheckMultiplayerSetup(){
    const auto old_output=output;
    const char* keys[]={"NewFrontEnd-TimeBias-1","Multiplayer-Help-5","NewFrontEnd-FriendlyFire-1",
        "NewFrontEnd-MaxPlayers-1","NewFrontEnd-PrivateSlots-1"};
    const char* labels[]={"Time limit","Auto balance","Friendly fire","Maximum players","Private slots"};
    const char* values[]={"10 minutes","On","Off","8","2"};
    const uint32_t offsets[]={0x38c,0x395,0x3b0,0x3a8,0x3ac};
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}})
    for(unsigned count:{3u,4u,5u}){
        output=size;keyboard_mode=1;Move(0,0);Drain();
        auto f=MakeList(10);auto& s=f.source;s.count=count;s.selected=0;s.back_action=17;
        for(unsigned i=0;i<count;++i){
            auto& r=s.rows[i];r.row=0x3000+i*0x100;r.enabled=1;
            r.table=i==1||i==2?0x487684:0x487730;r.callback=0x680000+offsets[i];
            r.actions=UC_HF_ROW_LEFT|UC_HF_ROW_RIGHT;
            std::strcpy(r.label,keys[i]);std::strcpy(f.labels[i],labels[i]);std::strcpy(f.values[i],values[i]);
        }
        // The original modes use all three time-setting identifiers.
        if(count!=3){std::strcpy(s.rows[0].label,count==4?"NewFrontEnd-TimeLimit-1":"NewFrontEnd-TimeLimit-3");s.rows[0].callback=0x680388;}
        std::strcpy(f.setup_help,"Choose the duration and rules for this multiplayer match. Select a setting to see its current value, then use the left and right controls to change it. Continue when everyone is ready. Private slots reserve places for invited players; the remaining places are available to other players.");
        CHECK(TrialMultiplayerSetup(s)&&TrialFrontendSupported(f));Publish(f);
        CheckMultiplayerHdToggle(f,f.labels[0]);
        CHECK(frontend_active&&hits.size()==count+2&&TrialFrontendOwns(s.owner,UC_HF_LIST));
        const auto view=trial_graphics::ViewBounds(float(size.width),float(size.height),true);
        const float sx=view.width/640.f,sy=view.height/480.f;
        auto point=[&](float x,unsigned row){return ImVec2(view.x+x*sx,view.y+(194+row*32)*sy);};
        auto click_row=[&](float x,unsigned row){const auto p=point(x,row);ClickPoint(p.x,p.y);};
        auto ordinary=[&](unsigned kind,unsigned index){
            UcHybridFrontendAction keep{};CHECK(!TrialFrontendTakeContinue(keep));
            const auto a=Take();CHECK(a.kind==kind&&a.index==index&&a.row==s.rows[index].row);
            CHECK(a.epoch==s.epoch&&a.owner==s.owner&&a.screen==s.screen);EmptyAction();
        };
        auto continued=[&](){
            UcHybridFrontendAction a{};CHECK(TrialFrontendTakeContinue(a));
            CHECK(a.kind==TRIAL_HF_CONTINUE&&a.epoch==s.epoch&&a.owner==s.owner&&a.screen==s.screen&&a.row==0&&a.index==0);
            CHECK(!TrialFrontendTakeContinue(a));EmptyAction();
        };
        bool help_found=false;
        for(const auto& t:text_bounds)if(t.window=="Original settings"&&std::abs(t.anchor.y-(view.y+100*sy))<.1f){
            CHECK(t.minimum.x>=view.x+50*sx&&t.maximum.x<=view.x+590*sx);
            CHECK(t.minimum.y>=view.y+95*sy&&t.maximum.y<view.y+180*sy);help_found=true;
        }
        CHECK(help_found);
        for(unsigned i=0;i<count;++i){
            CHECK(std::find(menu_text.begin(),menu_text.end(),labels[i])!=menu_text.end());
            CHECK(std::find(menu_text.begin(),menu_text.end(),values[i])!=menu_text.end());
            CHECK(std::abs(hits[i].a.y-(view.y+(185+i*32)*sy))<.1f);
            CHECK(hits[i].b.y<view.y+398*sy);
        }
        CHECK(std::find(menu_text.begin(),menu_text.end(),"GENERAL")==menu_text.end()); // Keep the original screen title.
        CHECK(std::find(menu_text.begin(),menu_text.end(),"Continue")!=menu_text.end());
        // Label clicks select without changing; arrows and the value change the original row.
        click_row(150,1);ordinary(UC_HF_SELECT,1);
        click_row(391,1);ordinary(UC_HF_LEFT,1);
        click_row(555,1);ordinary(UC_HF_RIGHT,1);
        click_row(450,1);ordinary(UC_HF_RIGHT,1);
        Key(ImGuiKey_LeftArrow);ordinary(UC_HF_LEFT,1);
        Key(ImGuiKey_RightArrow);ordinary(UC_HF_RIGHT,1);
        Key(ImGuiKey_DownArrow);ordinary(UC_HF_SELECT,2);
        Key(ImGuiKey_Enter);ordinary(UC_HF_RIGHT,2);
        Click(count);continued();Key(ImGuiKey_F);continued();
        Click(count+1);ordinary(UC_HF_BACK,0);
        RightClick();ordinary(UC_HF_BACK,0);Key(ImGuiKey_Q);ordinary(UC_HF_BACK,0);
        Key(ImGuiKey_Escape);ordinary(UC_HF_BACK,0);
        // Continue's dedicated consumer must not steal normal queued guest actions.
        for(unsigned kind:{UC_HF_SELECT,UC_HF_LEFT,UC_HF_RIGHT,UC_HF_BACK}){
            FrontendAction(f,kind,1);ordinary(kind,1);
        }
        Move(0,0);Drain();s.rows[1].enabled=0;++s.epoch;Publish(f);
        click_row(150,1);EmptyAction();click_row(555,1);EmptyAction();
        s.selected=1;++s.epoch;Move(0,0);Publish(f);Key(ImGuiKey_RightArrow);EmptyAction();
        s.rows[1].enabled=1;s.selected=0;++s.epoch;Publish(f);
        FrontendAction(f,TRIAL_HF_CONTINUE);const auto stale=f;++s.epoch;TrialFrontendPublish(f);Settle();EmptyAction();
        FrontendAction(stale,TRIAL_HF_CONTINUE);EmptyAction();
        // Held F cannot carry Continue into a new setup page.
        KeyEvent(ImGuiKey_F,true);DrawFrame();continued();++s.epoch;TrialFrontendPublish(f);Settle();EmptyAction();
        KeyEvent(ImGuiKey_F,true,true);DrawFrame();EmptyAction();KeyEvent(ImGuiKey_F,false);Settle();
        Key(ImGuiKey_F);continued();
        Click(count);auto transition=f;transition.source.source_kind|=UC_HF_TRANSITION;
        TrialFrontendPublish(transition);DrawFrame();Key(ImGuiKey_F);EmptyAction();
        CHECK(!TrialFrontendOwns(s.owner,UC_HF_LIST));
        ++s.epoch;Publish(f);Click(count);keyboard_mode=0;TrialFrontendPublish(f);DrawFrame();
        CHECK(!frontend_active&&!frontend_presentation.visible&&hits.empty());EmptyAction();
        keyboard_mode=1;++s.epoch;Publish(f);Key(ImGuiKey_F);continued();
        auto invalid=f;invalid.source.rows[1].table=0x487730;
        CHECK(!TrialFrontendSupported(invalid));Publish(invalid);CHECK(hits.empty());EmptyAction();
    }
    keyboard_mode=1;output=old_output;TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);Settle();Drain();
    std::puts("PASS multiplayer setup: original 3/4/5-row identities, values, mouse/keyboard changes, Continue/Back, bounded help, original/HD glyph toggle, stale/disabled/transition/controller guards");
}
static void CheckMainOrder(){
    const auto old_output=output;
    const bool old_available=trial_coop::Available();
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}})
    for(int device:{1,0})for(unsigned language:{0u,4u}){
        output=size;keyboard_mode=device;trial_language::active=language;
        trial_coop::Reset();trial_coop::SetAvailable(true);
        auto main=MakeList(1);
        main.source.rows[0].callback=0x271730;
        std::strcpy(main.source.rows[0].label,"NewFrontend-Singleplayer-1");
        std::strcpy(main.source.rows[1].label,"NewFrontEnd-Internet-2");
        main.source.rows[1].callback=0x255360;
        std::strcpy(main.labels[1],"Xbox Live");
        Publish(main);CHECK(hits.size()==7&&TrialFrontendOwns(main.source.owner,UC_HF_LIST));
        CHECK(hits[1].a.y>hits[0].a.y&&hits[1].a.x==hits[0].a.x);
        Click(2);CHECK(TrialOnlineGuideOpen());EmptyAction();TrialOnlineGuideSetOpen(false);Settle();
        trial_online_game_ready=true;CHECK(TrialOnlineGameAvailable());TrialOnlineGuideSetOpen(true);
        CHECK(TrialOnlineGameStart()&&!TrialOnlineGuideOpen());auto online=Take();
        CHECK(online.kind==UC_HF_ACTIVATE&&online.index==1&&online.row==main.source.rows[1].row);
        trial_online_game_ready=false;CHECK(!TrialOnlineGameAvailable()&&!TrialOnlineGameStart());Settle();
        Click(3);auto action=Take();CHECK(action.kind==UC_HF_ACTIVATE&&action.index==2&&action.row==main.source.rows[2].row);
        Click(4);action=Take();CHECK(action.kind==UC_HF_ACTIVATE&&action.index==3&&action.row==main.source.rows[3].row);
        Click(1);CHECK(coop_open);RightClick();CHECK(!coop_open);EmptyAction();
        // Pad selection follows visible order, retaining the inserted co-op row.
        ++main.source.epoch;Publish(main);Move(0,0);Drain();
        TrialFrontendPad(0,0,0,0,0);TrialFrontendPad(2,0,0,0,0);DrawFrame();
        TrialFrontendPad(0,0,0,0,0);DrawFrame();EmptyAction();
        TrialFrontendPad(0,255,0,0,0);DrawFrame();CHECK(coop_open);
        TrialFrontendPad(0,0,0,0,0);Settle();RightClick();CHECK(!coop_open);EmptyAction();
        main.source.rows[2].enabled=0;++main.source.epoch;Publish(main);Click(3);EmptyAction();
        // A retained Live selection opens the Guide without a legacy guest callback.
        main.source.selected=1;++main.source.epoch;Publish(main);Move(0,0);Drain();
        Key(ImGuiKey_Enter);CHECK(TrialOnlineGuideOpen());EmptyAction();TrialOnlineGuideSetOpen(false);Settle();
        main.online_signed_in=true;++main.source.epoch;Publish(main);
        Click(2);action=Take();CHECK(action.kind==UC_HF_ACTIVATE&&action.index==1&&!TrialOnlineGuideOpen());
        main.source.selected=1;++main.source.epoch;Publish(main);Move(0,0);Drain();
        Key(ImGuiKey_Enter);action=Take();CHECK(action.kind==UC_HF_ACTIVATE&&action.index==1&&!TrialOnlineGuideOpen());
        // Authentication can expire while the page keeps the same owner/epoch.
        main.online_signed_in=false;TrialFrontendPublish(main);Settle();Click(2);
        CHECK(TrialOnlineGuideOpen());EmptyAction();TrialOnlineGuideSetOpen(false);Settle();
        trial_coop::SetAvailable(false);++main.source.epoch;Publish(main);CHECK(hits.size()==6);
        Click(3);action=Take();CHECK(action.kind==UC_HF_ACTIVATE&&action.index==3);
    }
    trial_coop::Reset();trial_coop::SetAvailable(old_available);keyboard_mode=1;trial_language::active=0;output=old_output;
}
static void CheckCoopSelector(){
    const auto old_output=output;
    trial_coop::Reset();CHECK(trial_coop::Available());
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}}){
        output=size;auto main=MakeList(1);
        main.source.rows[0].callback=0x271730;
        std::strcpy(main.source.rows[0].label,"NewFrontend-Singleplayer-1");
        Publish(main);CHECK(hits.size()==main.source.count+3);
        Click(0);auto single=Take();
        CHECK(single.kind==UC_HF_ACTIVATE&&single.index==0&&single.row==main.source.rows[0].row);
        CHECK(!trial_coop::Requested()&&!trial_coop::Active()&&trial_coop::Available());
        Publish(main);Click(1);Settle();
        CHECK(!trial_coop::Requested()&&!trial_coop::Active());
        CHECK(coop_open&&hits.size()==14&&preview_records.size()==2);
        CHECK(std::count(menu_text.begin(),menu_text.end(),trial_language::Ui("Input device"))==2);
        for(unsigned base:{0u,6u}){
            CHECK(hits[base+1].b.y<hits[base+2].a.y&&hits[base+4].b.y<hits[base+5].a.y);
            CHECK(hits[base+2].b.x<=hits[base+3].a.x+.1f&&hits[base+3].b.x<=hits[base+4].a.x+.1f);
        }
        CHECK(preview_records[0].character==0&&preview_records[1].character==0);
        CHECK(preview_records[0].maximum.x<preview_records[1].minimum.x);
        for(const auto& r:preview_records){
            CHECK(r.minimum.x>=0&&r.maximum.x<=size.width&&r.minimum.y>0&&r.maximum.y<size.height);
            CHECK(r.maximum.y<hits[0].a.y);
        }
        // Mouse can choose either preview; keyboard and controller retain their own player.
        Move((hits[0].a.x+hits[1].b.x)*.5f,(hits[0].a.y+hits[0].b.y)*.5f);
        ImGui::GetIO().AddMouseWheelEvent(0,1);DrawFrame();Settle();
        CHECK(coop_menu.choice[0]==trial_coop::CharacterCount-1&&coop_menu.choice[1]==0);
        ImGui::GetIO().AddMouseWheelEvent(0,-1);DrawFrame();Settle();
        CHECK(coop_menu.choice[0]==0);
        Click(1);CHECK(coop_menu.choice[0]==1&&coop_menu.choice[1]==0);
        const auto second_clock=coop_preview_started[1];
        Key(ImGuiKey_LeftArrow);CHECK(coop_menu.choice[0]==0&&coop_preview_started[1]==second_clock);
        Click(7);CHECK(coop_menu.choice[1]==1&&coop_menu.choice[0]==0);
        Click(11);CHECK(!coop_menu.ready[1]); // no controller, no accidental deployment
        TrialCoopMenuPad(true,0,0,0,0,0);Settle();
        TrialCoopMenuPad(true,8,0,0,0,0);DrawFrame();
        TrialCoopMenuPad(true,0,0,0,0,0);Settle();
        CHECK(coop_menu.choice[1]==2&&coop_menu.choice[0]==0);
        TrialCoopMenuPad(true,0,255,0,0,0);DrawFrame();
        TrialCoopMenuPad(true,0,0,0,0,0);Settle();CHECK(coop_menu.ready[1]);
        Click(5);CHECK(coop_menu.ready[0]&&coop_menu.CanContinue());
        TrialCoopMenuPad(false,0,0,0,0,0);Settle();CHECK(!coop_menu.CanContinue()&&!coop_menu.ready[1]);
        TrialCoopMenuPad(true,0,0,0,0,0);Settle();Click(11);CHECK(coop_menu.ready[1]);
        Click(13);const auto action=Take();CHECK(action.kind==UC_HF_ACTIVATE&&action.index==0&&!coop_open);
        CHECK(trial_coop::Selected(0)==trial_coop::Character::TZero&&trial_coop::Selected(1)==trial_coop::Character::Banger);
        DrawFrame();CHECK(preview_records.empty());
        // A pending co-op deployment does not carry into Single Player.
        Publish(main);Click(0);single=Take();
        CHECK(single.kind==UC_HF_ACTIVATE&&single.index==0&&!trial_coop::Requested()&&!trial_coop::Active());
        CHECK(trial_coop::Available());
        Publish(main);Click(1);Settle();
        CHECK(coop_menu.choice[0]==0&&coop_menu.choice[1]==0&&preview_records[0].elapsed<.1);
        RightClick();CHECK(!coop_open&&preview_records.empty());EmptyAction();
        // Swap a single controller to Player 1 and prove keyboard arrows and
        // Enter now control Player 2 without changing either character choice.
        Publish(main);Click(1);Settle();
        auto solo=[](unsigned buttons,unsigned confirm=0){
            TrialCoopMenuPad(true,buttons,uint8_t(confirm),0,0,0);DrawFrame();
        };
        solo(0);Click(5);Click(11);CHECK(coop_menu.CanContinue());
        Click(4);CHECK(coop_menu.layout.first==0&&coop_menu.layout.second==-1);
        CHECK(!coop_menu.ready[0]&&!coop_menu.ready[1]);
        Click(5);Click(11);CHECK(coop_menu.CanContinue());
        Click(8,false);CHECK(coop_menu.layout.first==-1&&coop_menu.layout.second==0);
        // The release frame must already show the swap on both cards.
        for(const char* label:{"Keyboard and mouse","Controller 1"})
            CHECK(std::count(menu_text.begin(),menu_text.end(),trial_language::Ui(label))==1);
        CHECK(std::count(menu_text.begin(),menu_text.end(),trial_language::Ui("Cancel ready"))==0);
        Click(3);CHECK(coop_menu.layout.first==0&&coop_menu.layout.second==-1);
        Key(ImGuiKey_F1);CHECK(coop_menu.layout.first==-1);
        Key(ImGuiKey_F2);CHECK(coop_menu.layout.first==0);
        solo(0x100,255);solo(0x100,255);solo(0);
        CHECK(coop_menu.layout.first==-1&&!coop_menu.ready[0]&&!coop_menu.ready[1]);
        solo(0x100);solo(0);CHECK(coop_menu.layout.first==0);
        Key(ImGuiKey_RightArrow);CHECK(coop_menu.choice[0]==0&&coop_menu.choice[1]==1);
        solo(8);solo(0);solo(8);solo(0);CHECK(coop_menu.choice[0]==2&&coop_menu.choice[1]==1);
        Key(ImGuiKey_Enter);CHECK(coop_menu.ready[1]&&!coop_menu.ready[0]);
        solo(0,255);solo(0);CHECK(coop_menu.CanContinue()&&!trial_coop::Requested());
        solo(0,255);CHECK(!coop_open&&trial_coop::Requested()&&trial_coop::Port(0)==0&&trial_coop::Keyboard(1));
        CHECK(Take().kind==UC_HF_ACTIVATE);
        Publish(main);Click(0);CHECK(Take().kind==UC_HF_ACTIVATE&&!trial_coop::Requested());
        Publish(main);Click(1);Settle();
        auto pads=[](unsigned a,unsigned b){
            TrialCoopMenuPad(true,a&0x10f,(a&16)?255:0,(a&32)?255:0,0,0,0);
            TrialCoopMenuPad(true,b&0x10f,(b&16)?255:0,(b&32)?255:0,0,0,1);
            DrawFrame();
        };
        pads(16,16);pads(16,16);pads(0,0);
        CHECK(!coop_menu.ready[0]&&!coop_menu.ready[1]);
        pads(8,4);pads(8,4);pads(0,0);
        CHECK(coop_menu.choice[0]==1&&coop_menu.choice[1]==trial_coop::CharacterCount-1);
        pads(16,16);pads(0,0);CHECK(coop_menu.CanContinue()&&!trial_coop::Requested());
        pads(32,0);pads(0,0);CHECK(!coop_menu.ready[0]&&coop_menu.ready[1]);
        TrialCoopMenuPad(false,0,0,0,0,0,1);DrawFrame();
        CHECK(!coop_menu.ready[0]&&!coop_menu.ready[1]);
        pads(0,0);pads(0,0);pads(16,16);pads(0,0);pads(16,0);
        CHECK(!coop_open&&trial_coop::Requested()&&trial_coop::TwoPads());
        CHECK(Take().kind==UC_HF_ACTIVATE);
        CHECK(unsigned(trial_coop::Selected(0))==1&&unsigned(trial_coop::Selected(1))==trial_coop::CharacterCount-1);
        Publish(main);Click(0);CHECK(Take().kind==UC_HF_ACTIVATE&&!trial_coop::TwoPads());
    }
    trial_coop::Reset();trial_coop::SetAvailable(false);output=old_output;
}
static void CheckCoopCampaignHeader(){
    const auto old_output=output;
    trial_coop::Reset();trial_coop::SetAvailable(true);
    auto header_covered=[](){
        for(const auto* list:ImGui::GetDrawData()->CmdLists)for(int i=0;i+3<list->VtxBuffer.Size;++i){
            const auto* v=&list->VtxBuffer[i];
            if(v[0].pos.x==0&&v[0].pos.y==0&&v[2].pos.x==float(output.width)&&
               std::abs(v[2].pos.y-62*output.height/480.f)<.01f&&
               v[0].col==IM_COL32(0,0,0,255)&&v[2].col==IM_COL32(0,0,0,255))return true;
        }
        return false;
    };
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}}){
        output=size;auto levels=MakeList(1);levels.list_kind=0;levels.source.kind=UC_HF_LEVELS;
        Publish(levels);CHECK(!header_covered());const auto count=hits.size();
        CHECK(trial_coop::Request(trial_coop::Character::TZero,trial_coop::Character::Banger));
        DrawFrame();CHECK(header_covered()&&hits.size()==count);
        // Device-mode changes take effect at the guest's next frame publication.
        keyboard_mode=0;Publish(levels);CHECK(!header_covered());keyboard_mode=1;Publish(levels);
        trial_coop::Reset();DrawFrame();CHECK(!header_covered());
    }
    trial_coop::SetAvailable(false);output=old_output;
}
static void CheckVisualHandoff(const TrialFrontendFrame& f){
    keyboard_mode=1;Publish(f);const auto count=hits.size();CHECK(count&&ImGui::GetDrawData()->TotalVtxCount>100);
    FrontendAction(f,UC_HF_ACTIVATE,0); // Must be discarded by the real publisher.
    TrialFrontendFrame transition{};transition.source.epoch=f.source.epoch+1;
    transition.source.source_kind=UC_HF_TRANSITION;
    TrialGraphicsMenuContext(0,0,0,0);TrialFrontendPublish(transition);DrawFrame();
    CHECK(hits.size()==count&&ImGui::GetDrawData()->TotalVtxCount>100);
    if(f.list_kind==7)CheckPanelShade(0);
    if(f.source.kind==TRIAL_HF_NAME){
        // The transition retains the entire original-keyboard cover, not just
        // its footer. Inspect the actual production draw-list quad at all
        // three fixture resolutions, with input disabled independently.
        const float sx=output.width/640.f,sy=output.height/480.f;bool covered=false;
        for(const auto* list:ImGui::GetDrawData()->CmdLists)for(int i=0;i+3<list->VtxBuffer.Size;++i){
            const auto* v=&list->VtxBuffer[i];const auto black=IM_COL32(0,0,0,255);
            if(v[0].col==black&&v[1].col==black&&v[2].col==black&&v[3].col==black&&
               std::abs(v[0].pos.x-3*sx)<.01f&&std::abs(v[0].pos.y-73*sy)<.01f&&
               std::abs(v[2].pos.x-637*sx)<.01f&&std::abs(v[2].pos.y-379*sy)<.01f)covered=true;
        }
        CHECK(covered);
    }
    CHECK(frontend_presentation.visible&&frontend_presentation.transition&&!TrialGraphicsOpen());
    CHECK(!TrialFrontendOwns(f.source.owner,f.source.kind));EmptyAction();EmptyName();
    Click(0);Click(unsigned(count-1));Key(ImGuiKey_Enter);Key(ImGuiKey_Escape);Key(ImGuiKey_Q);RightClick();
    TrialFrontendPad(0,0,0,0,0);TrialFrontendPad(0,255,255,0,0);DrawFrame();
    TrialFrontendPad(0,0,0,0,0);EmptyAction();EmptyName();
    CHECK(hits.size()==count&&!PanelOpen());
    // Every supported page shares this lifecycle. A settled original menu
    // (Rewards, Objectives, confirmation or a legacy settings child) must
    // reveal its own pixels rather than retain an unrelated native footer.
    for(unsigned kind:{unsigned(UC_HF_NONE),unsigned(UC_HF_DIALOG),unsigned(UC_HF_LIST)}){
        TrialFrontendPublish(f);TrialFrontendPublish(transition);
        auto original=f;original.source.kind=kind;original.list_kind=0;original.delete_dialog=false;original.pause_dialog=false;original.source.title[0]=0;
        TrialFrontendPublish(original);DrawFrame();
        CHECK(hits.empty()&&ImGui::GetDrawData()->TotalVtxCount==0&&!frontend_presentation.visible);
        EmptyAction();EmptyName();
    }
    TrialFrontendPublish({});DrawFrame();CHECK(hits.empty());
}
static void CheckProfilesAndName(){
    // Native rows retain the original profile identities and save callbacks.
    keyboard_mode=1;
    auto profiles=MakeList(1);profiles.list_kind=0;profiles.source.kind=UC_HF_PROFILES;
    for(unsigned i=0;i<4;++i)profiles.profile_bounds[i]={100,100+55.f*i,440,42};
    profiles.profile_delete_mask=3;
    Publish(profiles);trial_online_game_ready=true;
    CHECK(!TrialOnlineGameStart());EmptyAction();
    profiles.profile_delete_mask=1;++profiles.source.epoch;Publish(profiles);
    CHECK(!TrialOnlineGameStart());auto resumed=Take();CHECK(resumed.kind==UC_HF_ACTIVATE&&resumed.index==0);
    CHECK(!TrialOnlineGameStart());EmptyAction();
    profiles.profile_delete_mask=0;++profiles.source.epoch;Publish(profiles);CHECK(!TrialOnlineGameStart());EmptyAction();
    trial_online_game_ready=false;profiles.profile_delete_mask=3;++profiles.source.epoch;
    Publish(profiles);CHECK(hits.size()==7);
    for(unsigned i=0;i<4;++i){
        CHECK(hits[i].name=="profile");
        CHECK(std::abs(hits[i].a.x-50.f*output.width/640.f)<.1f);
    }
    Click(2);auto ordinary=Take();CHECK(ordinary.kind==UC_HF_ACTIVATE&&ordinary.index==2);
    RightClick();ordinary=Take();CHECK(ordinary.kind==UC_HF_BACK);
    profiles.source.rows[1].enabled=0;++profiles.source.epoch;Publish(profiles);
    Click(1);EmptyAction();
    // Delete is a request for the original dialog, not an immediate save action.
    profiles.source.selected=0;++profiles.source.epoch;keyboard_mode=1;Publish(profiles);
    Click(5);ordinary=Take();CHECK(ordinary.kind==TRIAL_HF_DELETE&&ordinary.index==0);
    Key(ImGuiKey_Delete);ordinary=Take();CHECK(ordinary.kind==TRIAL_HF_DELETE&&ordinary.index==0);
    profiles.source.selected=3;++profiles.source.epoch;Publish(profiles);
    Click(5);Key(ImGuiKey_Delete);EmptyAction(); // empty slot
    // Controller directions can reach the original-profile footer's Delete.
    profiles.source.selected=0;++profiles.source.epoch;keyboard_mode=1;Publish(profiles);
    TrialFrontendPad(0,0,0,0,0);TrialFrontendPad(0,0,0,0,0);
    for(unsigned i=0;i<5;++i){TrialFrontendPad(2,0,0,0,0);DrawFrame();TrialFrontendPad(0,0,0,0,0);Drain();}
    // Traversing rows chose empty slot3, so Delete correctly does nothing.
    TrialFrontendPad(0,255,0,0,0);DrawFrame();EmptyAction();TrialFrontendPad(0,0,0,0,0);
    profiles.source.selected=0;++profiles.source.epoch;keyboard_mode=1;Publish(profiles);
    TrialFrontendPad(0,0,0,0,0);TrialFrontendPad(0,0,0,0,0);
    for(unsigned i=0;i<2;++i){TrialFrontendPad(4,0,0,0,0);DrawFrame();TrialFrontendPad(0,0,0,0,0);}
    TrialFrontendPad(0,255,0,0,0);DrawFrame();ordinary=Take();
    CHECK(ordinary.kind==TRIAL_HF_DELETE&&ordinary.index==0);TrialFrontendPad(0,0,0,0,0);

    auto deletion=MakeList(1);deletion.list_kind=0;deletion.source.kind=UC_HF_DIALOG;
    deletion.source.count=2;deletion.source.selected=1;deletion.delete_dialog=true;
    deletion.source.owner=0x7400;deletion.source.screen=profiles.source.screen;
    deletion.source.rows[0].callback=0x284580;deletion.source.rows[1].callback=0x284310;
    std::strcpy(deletion.delete_name,"Alice");
    KeyEvent(ImGuiKey_Enter,true);Publish(deletion);CHECK(hits.size()==2);EmptyAction();
    DrawFrame();EmptyAction();KeyEvent(ImGuiKey_Enter,false);Settle();
    Key(ImGuiKey_Enter);ordinary=Take();CHECK(ordinary.kind==UC_HF_ACTIVATE&&ordinary.index==1); // default No
    for(auto key:{ImGuiKey_Escape,ImGuiKey_Q}){Key(key);ordinary=Take();CHECK(ordinary.kind==UC_HF_BACK);}
    RightClick();ordinary=Take();CHECK(ordinary.kind==UC_HF_BACK);
    Click(0);ordinary=Take();CHECK(ordinary.kind==UC_HF_ACTIVATE&&ordinary.index==0);
    ++deletion.source.epoch;Publish(deletion);Key(ImGuiKey_LeftArrow);Key(ImGuiKey_Space);
    ordinary=Take();CHECK(ordinary.kind==UC_HF_ACTIVATE&&ordinary.index==0);
    ++deletion.source.epoch;Publish(deletion);
    TrialFrontendPad(0,0,0,0,0);TrialFrontendPad(0,0,0,0,0);
    TrialFrontendPad(4,0,0,0,0);DrawFrame();TrialFrontendPad(0,0,0,0,0);
    TrialFrontendPad(0,255,0,0,0);DrawFrame();ordinary=Take();CHECK(ordinary.kind==UC_HF_ACTIVATE&&ordinary.index==0);
    TrialFrontendPad(0,0,0,0,0);TrialFrontendPad(0,0,255,0,0);DrawFrame();ordinary=Take();CHECK(ordinary.kind==UC_HF_BACK);
    TrialFrontendPad(0,0,0,0,0);
    deletion.source.rows[0].enabled=0;++deletion.source.epoch;Publish(deletion);
    Click(0);EmptyAction();Key(ImGuiKey_LeftArrow);Key(ImGuiKey_Enter);EmptyAction();
    Click(1);ordinary=Take();CHECK(ordinary.kind==UC_HF_ACTIVATE&&ordinary.index==1);
    auto stale_deletion=deletion;--stale_deletion.source.epoch;FrontendAction(stale_deletion,UC_HF_ACTIVATE,0);EmptyAction();
    // Closing or changing the original screen invalidates pending acceptance.
    FrontendAction(deletion,UC_HF_ACTIVATE,1);TrialFrontendPublish({});DrawFrame();EmptyAction();
    CheckVisualHandoff(deletion);

    auto name=MakeList(1);name.list_kind=0;name.source.kind=TRIAL_HF_NAME;
    name.source.count=1;name.source.owner=0x7100;name.source.screen=0x7200;
    name.source.rows[0].row=0x51d71c;name.name_capacity=15;
    std::strcpy(name.name,"Unit");
    // ImGui may still contain a second old-page Enter when the first one opens
    // the text editor. It must neither submit the name nor steal text focus.
    profiles.source.selected=3;++profiles.source.epoch;keyboard_mode=1;Publish(profiles);Move(0,0);Drain();
    CHECK(KeyEvent(ImGuiKey_Enter,true));CHECK(KeyEvent(ImGuiKey_Enter,false));
    CHECK(KeyEvent(ImGuiKey_Enter,true));CHECK(KeyEvent(ImGuiKey_Enter,false));
    DrawFrame();ordinary=Take();CHECK(ordinary.kind==UC_HF_ACTIVATE&&ordinary.index==3);
    TrialGraphicsMenuContext(0x800,name.source.screen,name.source.owner,0);TrialFrontendPublish(name);
    for(unsigned i=0;i<8;++i){DrawFrame();EmptyName();EmptyAction();}
    CHECK(native_confirm_generation.load()==0);
    CHECK(KeyEvent(ImGuiKey_Space,true));CHECK(native_confirm_generation.load()==0);
    KeyEvent(ImGuiKey_Space,false);Settle();EmptyName();
    CHECK(hits.size()==2);
    CHECK(TrialFrontendOwns(name.source.owner,TRIAL_HF_NAME));
    // InputText uses real ImGui character/filter events, including Q as text.
    Key(ImGuiKey_End);Type(" Q7!_");auto edit=TakeName();
    CHECK(edit.identity.kind==UC_HF_SELECT&&!std::strcmp(edit.text,"Unit Q7"));
    CHECK(edit.identity.row==0x51d71c&&edit.identity.owner==name.source.owner);
    EmptyAction();Key(ImGuiKey_Backspace);edit=TakeName();CHECK(!std::strcmp(edit.text,"Unit Q"));
    Type("123456789012345");edit=TakeName();CHECK(std::strlen(edit.text)==15);
    Key(ImGuiKey_Enter);auto accept=TakeName();CHECK(accept.identity.kind==UC_HF_ACTIVATE&&std::strlen(accept.text)==15);
    CHECK(native_confirm_generation.load()==0); // InputText owns name submission.
    // An original validation error preserves the edited draft and can be
    // corrected without losing focus or interpreting Q as the Back command.
    std::strcpy(name.name_error,"This profile name already exists.");
    TrialFrontendPublish(name);Settle();Key(ImGuiKey_End);Key(ImGuiKey_Backspace);edit=TakeName();CHECK(std::strlen(edit.text)==14);
    Key(ImGuiKey_Escape);auto cancel=TakeName();CHECK(cancel.identity.kind==UC_HF_BACK);EmptyAction();
    RightClick();cancel=TakeName();CHECK(cancel.identity.kind==UC_HF_BACK);EmptyAction();

    // The original controller keyboard remains usable. Returning to keyboard
    // mode acquires its current text, not a stale earlier PC draft.
    keyboard_mode=0;TrialFrontendPublish(name);Settle();CHECK(hits.empty());
    CHECK(!TrialFrontendOwns(name.source.owner,TRIAL_HF_NAME));EmptyName();
    std::strcpy(name.name,"Pad Name");name.name_error[0]=0;keyboard_mode=1;
    TrialFrontendPublish(name);Settle();Key(ImGuiKey_End);Type("Q");edit=TakeName();
    CHECK(!std::strcmp(edit.text,"Pad NameQ"));

    // Blank input is deliberately forwarded to the retail default-name
    // validator. Identity and terminal action checks protect stale submissions.
    TrialFrontendNameAction(name,UC_HF_ACTIVATE,"");
    TrialFrontendNameAction(name,UC_HF_SELECT,"overwrite");
    accept=TakeName();CHECK(accept.identity.kind==UC_HF_ACTIVATE&&!accept.text[0]);
    auto stale=name;++stale.source.epoch;TrialFrontendNameAction(stale,UC_HF_ACTIVATE,"stale");EmptyName();
    TrialFrontendNameAction(name,UC_HF_ACTIVATE,"bad!");EmptyName();
    TrialFrontendNameAction(name,UC_HF_ACTIVATE,"1234567890123456");EmptyName();
    TrialFrontendPublish({});Settle();EmptyName();
    CheckVisualHandoff(profiles);CheckVisualHandoff(name);
}
static void CheckLegacyFogSettings(){
    // All prior combinations still load without becoming dirty. Inactive flags
    // are preserved when saving an unrelated setting, including Off+Smooth and
    // Distant+Smooth profiles made by the previous two-control menu.
    for(bool distance:{false,true})for(unsigned mode:{0u,1u})for(bool smooth:{false,true}){
        TrialDistanceFog=distance;TrialFogDistanceMode=mode;TrialSmoothFog=smooth;
        const unsigned expected=!distance?0:mode==1?3:smooth?2:1;
        ReadDraft();CHECK(draft_fog_mode==expected&&!Dirty());
        draft_fps=!draft_fps;CHECK(Dirty());CHECK(Apply());
        CHECK(TrialDistanceFog==distance&&TrialFogDistanceMode==mode&&TrialSmoothFog==smooth&&!Dirty());
        draft_fog_mode=(expected+1)%4;fail_apply=true;CHECK(!Apply());fail_apply=false;
        CHECK(TrialDistanceFog==distance&&TrialFogDistanceMode==mode&&TrialSmoothFog==smooth&&Dirty());
        ReadDraft();CHECK(draft_fog_mode==expected&&!Dirty()); // Discard restores the effective mode.
    }
    TrialDistanceFog=true;TrialFogDistanceMode=0;TrialSmoothFog=false;ReadDraft();
}
static void CheckControls(const TrialFrontendFrame& options){
    auto footer=[&](unsigned i){Click(unsigned(hits.size())-4+i);};
    auto display_row=[](unsigned action){
        for(unsigned row=0;row<ControlsCount();++row)if(ControlsAction(row)==action)return row;
        CHECK(false);return 0u;
    };
    auto control_hit=[&](unsigned action,unsigned slot=0){
        const unsigned row=display_row(action);controls_scroll=std::min(row,ControlsCount()-8);Settle();
        const float y=(148+(row-controls_scroll)*20)*output.height/480.f;
        for(unsigned i=1;i<hits.size();++i)if((hits[i].name=="setting"||hits[i].name=="binding")&&hits[i].a.y<=y&&hits[i].b.y>y){
            if(!slot)return i;--slot;
        }
        CHECK(false);return 0u;
    };
    auto scroll=[&](float delta){Move(300*output.width/640.f,200*output.height/480.f);keyboard_mode=1;ImGui::GetIO().AddMouseWheelEvent(0,delta);DrawFrame();Settle();};
    auto open=[&](){
        Publish(options);Click(0);CHECK(PanelOpen()&&settings_page==1);
        // Hovering the existing original row legitimately publishes SELECT.
        // The host intercepts activation, not that guest selection update.
        UcHybridFrontendAction selected{};
        if(TrialFrontendTakeAction(selected))CHECK(selected.kind==UC_HF_SELECT&&selected.index==0&&selected.row==options.source.rows[0].row);
        EmptyAction();
    };
    trial_controls::live_controls=trial_controls::second_controls=trial_controls::Defaults();controls_device=controls_player=0;
    open();CHECK(hits[1].name=="setting"&&ControlsMixedInput(ControlsAction(0))&&ControlsMouseSensitivity(ControlsAction(1)));
    CHECK(std::strcmp(ControlsName(0),"Reload")==0);
    CHECK(std::strcmp(ControlsName(28),"Interact / dialogue skip")==0);
    CHECK(&ControlsBinding(0,0)!=&ControlsBinding(28,0));
    CHECK(std::strcmp(ControlsName(2),"Next Firearm")==0&&std::strcmp(ControlsName(29),"Previous Firearm")==0);
    CHECK(display_row(29)==display_row(2)+1&&ControlsSlots(2)==2&&ControlsSlots(29)==2);
    CHECK(&ControlsBinding(2,0)!=&ControlsBinding(29,0));
    CHECK(&ControlsBinding(29,1)==&controls_draft.previous_firearm[1]);
    CHECK(std::strcmp(ControlsGroup(display_row(2)),"COMBAT / INTERACTION")==0&&std::strcmp(ControlsGroup(display_row(18)),"MOVEMENT / AIMING")==0);
    CHECK(std::strcmp(ControlsGroup(display_row(24)),"TEAMMATE ORDERS")==0&&std::strcmp(ControlsGroup(display_row(8)),"MENU CONTROLS")==0);
    CHECK(display_row(43)==display_row(10)+1&&ControlsProfile(43)&&ControlsSlots(43)==1);
    CHECK(!std::strcmp(ControlsName(43),"Crouch mode")&&!std::strcmp(ControlsGroup(display_row(43)),"MOVEMENT / AIMING"));
    CHECK(ControlsHealthPack(30));
    CHECK(&ControlsBinding(30,0)==&controls_draft.health_pack[0][0]);
    CHECK(display_row(34)==display_row(30)+1&&ControlsHealPartner(34)&&ControlsSlots(34)==2);
    CHECK(&ControlsBinding(34,0)==&controls_draft.heal_partner[0]);
    for(unsigned device=0;device<2;++device){
        controls_device=device;CHECK(ControlsCount()==(device?46u:44u));bool seen[50]{};
        for(unsigned row=0;row<ControlsCount();++row){const auto action=ControlsAction(row);CHECK(action<50&&!seen[action]);seen[action]=true;}
        CHECK(seen[47]&&ControlsSlots(47)==1&&!ControlsBindingAction(47)&&!ControlsProfile(47)&&!ControlsDeadzone(47));
        CHECK(seen[48]&&ControlsWeaponWheel(48)&&ControlsSlots(48)==2&&ControlsBindingAction(48)&&!ControlsProfile(48)&&!ControlsDeadzone(48));
        CHECK(!std::strcmp(ControlsName(48),"Guns wheel")&&!std::strcmp(ControlsGroup(display_row(48)),"COMBAT / INTERACTION"));
        CHECK(&ControlsBinding(48,1)==&controls_draft.wheel_binding[device][1]);
        CHECK(seen[49]&&ControlsWeaponWheel(49)&&ControlsSlots(49)==2&&ControlsBindingAction(49)&&!ControlsProfile(49)&&!ControlsDeadzone(49));
        CHECK(!std::strcmp(ControlsName(49),"Melee / throwables wheel")&&!std::strcmp(ControlsGroup(display_row(49)),"COMBAT / INTERACTION"));
        CHECK(&ControlsBinding(49,1)==&controls_draft.melee_wheel_binding[device][1]&&display_row(49)==display_row(48)+1);
        for(unsigned action=0;action<(device?43u:40u);++action)CHECK(seen[action]);
        if(!device)for(unsigned action=40;action<47;++action)CHECK(seen[action]==(action==43));
        if(device)CHECK(std::strcmp(ControlsName(2),"Firearms")==0&&!ControlsPreviousFirearm(29));
    }
    controls_device=0;CHECK(display_row(28)==display_row(0)+1);
    CHECK(ControlsMouseInvert(33)&&ControlsSlots(33)==1);
    CHECK(std::strcmp(ControlsName(33),"Invert mouse look")==0);

    for(unsigned device:{0u,1u}){
        controls_device=device;ControlsReadDraft();Settle();
        const auto other=trial_controls::Snapshot(1);
        CHECK(!controls_draft.mixed_input&&!std::strcmp(ControlsName(47),"Controller + mouse"));
        CHECK(!std::strcmp(ControlsGroup(display_row(47)),"INPUT SETTINGS"));
        const auto hit=hits[control_hit(47)];
        ClickPoint(hit.b.x-35*float(output.width)/640,(hit.a.y+hit.b.y)/2);
        CHECK(controls_draft.mixed_input==1&&ControlsDirty()&&controls_capture_action<0);
        keyboard_mode=0;frontend_events=64;DrawFrame();CHECK(controls_draft.mixed_input==1);
        fail_apply=true;footer(0);fail_apply=false;
        CHECK(ControlsDirty()&&!trial_controls::Snapshot().mixed_input);
        footer(1);CHECK(!controls_draft.mixed_input&&!ControlsDirty());
        control_hit(47);Click(1);Key(ImGuiKey_Enter);
        CHECK(controls_draft.mixed_input==1&&controls_capture_action<0);
        footer(0);CHECK(trial_controls::Snapshot().mixed_input==1&&!ControlsDirty());
        footer(2);CHECK(!controls_draft.mixed_input&&ControlsDirty());
        footer(1);CHECK(controls_draft.mixed_input==1&&!ControlsDirty());
        control_hit(47);Click(1);keyboard_mode=0;frontend_events=16;DrawFrame();
        CHECK(!controls_draft.mixed_input&&controls_capture_action<0);
        keyboard_mode=0;frontend_events=32;DrawFrame();CHECK(controls_draft.mixed_input==1);
        footer(2);footer(0);CHECK(!trial_controls::Snapshot().mixed_input&&!ControlsDirty());
        const auto unchanged=trial_controls::Snapshot(1);CHECK(!std::memcmp(&other,&unchanged,sizeof(other)));
    }
    controls_device=0;ControlsReadDraft();Settle();

    CHECK(!ControlsDirty());
    unsigned native_before[7];std::memcpy(native_before,profile_draft,sizeof(native_before));
    auto crouch_hit=hits[control_hit(43)];ClickPoint(crouch_hit.a.x+2,(crouch_hit.a.y+crouch_hit.b.y)*.5f);
    Key(ImGuiKey_RightArrow);CHECK(profile_draft[3]!=(native_before[3])&&ControlsDirty()&&controls_capture_action<0);
    footer(0);CHECK(!ControlsDirty()&&profile_live[3]==(native_before[3]^1));
    for(unsigned i=0;i<7;++i)if(i!=3)CHECK(profile_live[i]==native_before[i]);
    crouch_hit=hits[control_hit(43)];ClickPoint(crouch_hit.a.x+2,(crouch_hit.a.y+crouch_hit.b.y)*.5f);
    Key(ImGuiKey_LeftArrow);footer(0);CHECK(!ControlsDirty()&&!std::memcmp(profile_live,native_before,sizeof(native_before)));
    for(const auto* description:control_help)CHECK(std::strlen(description)>20);
    auto source=[](unsigned value){
        auto& capture=controls_player?trial_controls::second_capture:trial_controls::capture;
        capture.Sample(0,0,true);
        capture.Sample(controls_device?0:value,controls_device?value:0,true);
        DrawFrame();Settle();
    };
    // Both wheels are held inputs, with replacement in both directions and
    // between wheels, without interpreting their stable IDs as native options.
    for(unsigned page:{0u,1u,2u})for(unsigned kind=0;kind<2;++kind){
        controls_device=page?1:0;controls_player=page==2;ControlsReadDraft();Settle();
        const auto original=trial_controls::Snapshot(controls_player),other=trial_controls::Snapshot(1-controls_player);
        const unsigned action=48+kind,existing=controls_device?0:19,binding=controls_device?1:'S';
        const unsigned default_key=controls_device?0u:kind?unsigned('G'):unsigned(VK_TAB);
        CHECK(ControlsBinding(action,0)==default_key);
        ControlsBegin(action,0);DrawFrame();Settle();source(binding);
        CHECK(controls_conflict_action==int(existing));Click(0);
        CHECK(ControlsBinding(action,0)==binding&&!ControlsBinding(existing,0));
        ControlsBegin(existing,0);DrawFrame();Settle();source(binding);
        CHECK(controls_conflict_action==int(action));Click(0);
        CHECK(!ControlsBinding(action,0)&&ControlsBinding(existing,0)==binding);
        footer(1);CHECK(!ControlsDirty());
        ControlsBegin(action,1);DrawFrame();Settle();source(controls_device?17:256);
        CHECK(controls_capture_action==int(action)&&controls_conflict_action<0&&!ControlsBinding(action,1));
        CHECK(message=="Weapon wheel needs a key or button that can be held.");
        source(controls_device?24:257);CHECK(controls_capture_action==int(action)&&!ControlsDirty());
        Key(ImGuiKey_Escape);Settle();CHECK(controls_capture_action<0);
        ControlsBegin(action,1);DrawFrame();Settle();source(binding);CHECK(controls_conflict_action==int(existing));Click(1);
        CHECK(ControlsBinding(existing,0)==binding&&ControlsBinding(action,1)==binding);
        fail_apply=true;footer(0);fail_apply=false;
        auto saved=trial_controls::Snapshot(controls_player);CHECK(ControlsDirty()&&!std::memcmp(&saved,&original,sizeof(saved)));
        footer(0);CHECK(!ControlsDirty()&&ControlsBinding(action,1)==binding);
        saved=trial_controls::Snapshot(controls_player);CHECK((kind?saved.melee_wheel_binding:saved.wheel_binding)[controls_device][1]==binding);
        footer(2);CHECK(ControlsDirty()&&!ControlsBinding(action,1));
        CHECK(ControlsBinding(action,0)==default_key);
        footer(1);CHECK(!ControlsDirty()&&ControlsBinding(action,1)==binding);
        footer(2);footer(0);CHECK(!ControlsDirty());
        // Replace an existing action with one wheel, then move that exact
        // source to the other wheel, proving each cross-wheel conflict scan.
        const unsigned other_action=kind?48:49;
        ControlsBegin(other_action,1);DrawFrame();Settle();source(binding);CHECK(controls_conflict_action==int(existing));Click(0);
        ControlsBegin(action,1);DrawFrame();Settle();source(binding);CHECK(controls_conflict_action==int(other_action));Click(0);
        CHECK(ControlsBinding(action,1)==binding&&!ControlsBinding(other_action,1)&&!ControlsBinding(existing,0));
        footer(1);CHECK(!ControlsDirty());
        const auto unchanged=trial_controls::Snapshot(1-controls_player);CHECK(!std::memcmp(&other,&unchanged,sizeof(other)));
        (controls_player?trial_controls::second_controls:trial_controls::live_controls)=original;
    }
    for(unsigned player:{0u,1u})for(unsigned stick:{0u,1u}){
        controls_device=1;controls_player=player;ControlsReadDraft();
        const auto original=trial_controls::Snapshot(player),other=trial_controls::Snapshot(1-player);
        CHECK(original.deadzone[stick]==31);
        const unsigned action=ControlsProfileStart()+7+stick;
        CHECK(ControlsDeadzone(action)&&ControlsSlots(action)==1&&!std::strcmp(ControlsGroup(display_row(action)),"INPUT SETTINGS"));
        const auto hit=hits[control_hit(action)];const float y=(hit.a.y+hit.b.y)*.5f;
        auto drag=[&](float x){Move(x*output.width/640.f,y);DrawFrame();};
        drag(418);ImGui::GetIO().AddMouseButtonEvent(0,true);DrawFrame();
        CHECK(controls_draft.deadzone[stick]==0&&ControlsDirty()&&controls_capture_action<0);
        drag(480);CHECK(controls_draft.deadzone[stick]==16);
        drag(542);CHECK(controls_draft.deadzone[stick]==31);
        drag(418);ImGui::GetIO().AddMouseButtonEvent(0,false);Settle();
        Key(ImGuiKey_LeftArrow);CHECK(controls_draft.deadzone[stick]==0);
        for(unsigned value=1;value<=31;++value){Key(ImGuiKey_RightArrow);CHECK(controls_draft.deadzone[stick]==value);}
        Key(ImGuiKey_RightArrow);CHECK(controls_draft.deadzone[stick]==31);
        Key(ImGuiKey_LeftArrow);CHECK(controls_draft.deadzone[stick]==30);
        keyboard_mode=0;frontend_events=64;DrawFrame();CHECK(controls_draft.deadzone[stick]==30&&controls_capture_action<0);
        CHECK(controls_draft.deadzone[1-stick]==original.deadzone[1-stick]);
        fail_apply=true;footer(0);fail_apply=false;
        auto saved=trial_controls::Snapshot(player);CHECK(ControlsDirty()&&!std::memcmp(&saved,&original,sizeof(saved)));
        footer(1);CHECK(!ControlsDirty()&&controls_draft.deadzone[stick]==31);
        const auto restored=hits[control_hit(action)];
        ClickPoint(restored.a.x+2,(restored.a.y+restored.b.y)*.5f);
        keyboard_mode=0;frontend_events=16;DrawFrame();CHECK(controls_draft.deadzone[stick]==30);
        keyboard_mode=0;frontend_events=32;DrawFrame();CHECK(controls_draft.deadzone[stick]==31);
        Key(ImGuiKey_LeftArrow);footer(0);
        CHECK(!ControlsDirty()&&trial_controls::Snapshot(player).deadzone[stick]==30);
        ControlsReadDraft();Settle();CHECK(controls_draft.deadzone[stick]==30);
        footer(2);CHECK(ControlsDirty()&&controls_draft.deadzone[0]==31&&controls_draft.deadzone[1]==31);
        footer(1);CHECK(!ControlsDirty()&&controls_draft.deadzone[stick]==30);
        footer(2);footer(0);CHECK(!ControlsDirty()&&trial_controls::Snapshot(player).deadzone[stick]==31);
        const auto unchanged=trial_controls::Snapshot(1-player);CHECK(!std::memcmp(&other,&unchanged,sizeof(other)));
    }
    // Tab must pass every one-slot setting and slider, then reach Apply.
    for(unsigned page:{0u,1u,2u}){
        controls_device=page?1:0;controls_player=page==2;ControlsReadDraft();
        const auto original=trial_controls::Snapshot(controls_player),other=trial_controls::Snapshot(1-controls_player);
        const auto hit=hits[control_hit(ControlsAction(0))];
        ClickPoint(hit.a.x+2,(hit.a.y+hit.b.y)*.5f);
        if(controls_device)controls_draft.deadzone[0]=0;else controls_draft.sensitivity=1;
        const auto before=controls_applied;
        for(unsigned row=0;row<ControlsCount();++row){
            const auto action=ControlsAction(row);
            const unsigned tabs=ControlsSlots(action)>1&&!ControlsLookSlider(action)?2:1;
            for(unsigned slot=0;slot<tabs;++slot){
                CHECK(row>=controls_scroll&&row<controls_scroll+8);
                const float y=(138+(row-controls_scroll)*20)*output.height/480.f;
                const auto* window=ImGui::FindWindowByName("Burner controls");CHECK(window&&window->Active);
                bool selected=false;
                for(const auto& vertex:window->DrawList->VtxBuffer)
                    if(vertex.col==IM_COL32(159,173,162,57)&&std::abs(vertex.pos.x-50*output.width/640.f)<.1f&&std::abs(vertex.pos.y-y)<.1f)selected=true;
                CHECK(selected);Key(ImGuiKey_Tab);
            }
        }
        Key(ImGuiKey_Enter);CHECK(controls_applied==before+1&&!ControlsDirty()&&controls_capture_action<0);
        const auto unchanged=trial_controls::Snapshot(1-controls_player);CHECK(!std::memcmp(&other,&unchanged,sizeof(other)));
        (controls_player?trial_controls::second_controls:trial_controls::live_controls)=original;
    }
    for(unsigned page:{0u,1u,2u}){
        controls_device=page?1:0;controls_player=page==2;ControlsReadDraft();
        const auto other=trial_controls::Snapshot(1-controls_player);
        const unsigned action=controls_device?33:39,row=display_row(action);
        CHECK(ControlsMovementInertia(action)&&ControlsSlots(action)==1);
        CHECK(!std::strcmp(ControlsName(action),"Movement inertia")&&!std::strcmp(ControlsGroup(row),"INPUT SETTINGS"));
        controls_scroll=row;Settle();CHECK(controls_draft.movement_inertia==1);
        Click(1);CHECK(controls_draft.movement_inertia==1&&controls_capture_action<0);
        const auto hit=hits[1];ClickPoint(hit.b.x-35*float(output.width)/640,(hit.a.y+hit.b.y)/2);
        CHECK(!controls_draft.movement_inertia&&ControlsDirty()&&controls_capture_action<0);
        keyboard_mode=0;frontend_events=64;DrawFrame();CHECK(!controls_draft.movement_inertia);
        fail_apply=true;footer(0);fail_apply=false;
        CHECK(ControlsDirty()&&trial_controls::Snapshot(controls_player).movement_inertia==1);
        footer(1);CHECK(controls_draft.movement_inertia==1&&!ControlsDirty());
        controls_scroll=row;Settle();Click(1);
        keyboard_mode=0;frontend_events=16;DrawFrame();CHECK(!controls_draft.movement_inertia&&controls_capture_action<0);
        keyboard_mode=0;frontend_events=32;DrawFrame();CHECK(controls_draft.movement_inertia==1);
        Key(ImGuiKey_Enter);CHECK(!controls_draft.movement_inertia);
        footer(0);CHECK(!ControlsDirty()&&!trial_controls::Snapshot(controls_player).movement_inertia);
        footer(2);CHECK(controls_draft.movement_inertia==1&&ControlsDirty());
        footer(1);CHECK(!controls_draft.movement_inertia&&!ControlsDirty());
        const auto unchanged=trial_controls::Snapshot(1-controls_player);
        CHECK(!std::memcmp(&other,&unchanged,sizeof(other)));
        footer(2);footer(0);CHECK(trial_controls::Snapshot(controls_player).movement_inertia==1);
    }
    // Defaults must include newer actions, preserve the other device/player,
    // and remain a draft until the same footer's Apply action is selected.
    for(unsigned page:{0u,1u,2u}){
        controls_device=page?1:0;controls_player=page==2;ControlsReadDraft();Settle();
        const auto original=trial_controls::Snapshot(controls_player);
        const auto other=trial_controls::Snapshot(1-controls_player);
        unsigned original_native[7];std::memcpy(original_native,profile_draft,sizeof(original_native));
        const unsigned custom_native[]={0,1,0,0,0,23,77};
        std::memcpy(profile_draft,custom_native,sizeof(custom_native));
        controls_draft.walk_mode=1;
        controls_draft.deadzone[0]=3;controls_draft.deadzone[1]=4;
        for(unsigned device=0;device<2;++device){
            controls_draft.walk_binding[device][0]=device?22:'B';
            controls_draft.walk_binding[device][1]=device?23:'N';
            controls_draft.hud_binding[device][0]=device?20:'M';
            controls_draft.hud_binding[device][1]=device?21:'O';
            controls_draft.wheel_binding[device][0]=device?15:'Q';
            controls_draft.wheel_binding[device][1]=device?16:'B';
            controls_draft.melee_wheel_binding[device][0]=device?13:'N';
            controls_draft.melee_wheel_binding[device][1]=device?14:'O';
        }
        footer(0);CHECK(!ControlsDirty());
        const auto custom=trial_controls::Snapshot(controls_player);
        const auto defaults=trial_controls::Defaults();
        CHECK(!std::memcmp(controls_player?custom.native_profile:profile_live,custom_native,sizeof(custom_native)));
        unsigned expected_native[7];std::memcpy(expected_native,controls_device?defaults.native_profile:custom_native,sizeof(expected_native));
        expected_native[3]=defaults.native_profile[3];
        footer(2);
        CHECK(ControlsDirty()&&controls_draft.walk_mode==defaults.walk_mode);
        CHECK(controls_draft.deadzone[0]==(controls_device?31u:3u)&&controls_draft.deadzone[1]==(controls_device?31u:4u));
        CHECK(!std::memcmp(controls_draft.walk_binding[controls_device],defaults.walk_binding[controls_device],sizeof(defaults.walk_binding[0])));
        CHECK(!std::memcmp(controls_draft.hud_binding[controls_device],defaults.hud_binding[controls_device],sizeof(defaults.hud_binding[0])));
        CHECK(!std::memcmp(controls_draft.wheel_binding[controls_device],defaults.wheel_binding[controls_device],sizeof(defaults.wheel_binding[0])));
        CHECK(!std::memcmp(controls_draft.melee_wheel_binding[controls_device],defaults.melee_wheel_binding[controls_device],sizeof(defaults.melee_wheel_binding[0])));
        CHECK(!std::memcmp(controls_draft.walk_binding[1-controls_device],custom.walk_binding[1-controls_device],sizeof(defaults.walk_binding[0])));
        CHECK(!std::memcmp(controls_draft.hud_binding[1-controls_device],custom.hud_binding[1-controls_device],sizeof(defaults.hud_binding[0])));
        CHECK(!std::memcmp(controls_draft.wheel_binding[1-controls_device],custom.wheel_binding[1-controls_device],sizeof(defaults.wheel_binding[0])));
        CHECK(!std::memcmp(controls_draft.melee_wheel_binding[1-controls_device],custom.melee_wheel_binding[1-controls_device],sizeof(defaults.melee_wheel_binding[0])));
        auto live=trial_controls::Snapshot(controls_player);
        CHECK(!std::memcmp(&live,&custom,sizeof(live)));
        CHECK(!std::memcmp(profile_draft,expected_native,sizeof(expected_native)));
        CHECK(!std::memcmp(controls_player?live.native_profile:profile_live,custom_native,sizeof(custom_native)));
        footer(1);CHECK(!ControlsDirty()&&controls_draft.walk_mode==1);
        CHECK(!std::memcmp(profile_draft,custom_native,sizeof(custom_native)));
        CHECK(controls_draft.deadzone[0]==3&&controls_draft.deadzone[1]==4);
        CHECK(!std::memcmp(controls_draft.walk_binding,custom.walk_binding,sizeof(custom.walk_binding)));
        CHECK(!std::memcmp(controls_draft.hud_binding,custom.hud_binding,sizeof(custom.hud_binding)));
        CHECK(!std::memcmp(controls_draft.wheel_binding,custom.wheel_binding,sizeof(custom.wheel_binding)));
        CHECK(!std::memcmp(controls_draft.melee_wheel_binding,custom.melee_wheel_binding,sizeof(custom.melee_wheel_binding)));
        footer(2);footer(0);CHECK(!ControlsDirty());
        live=trial_controls::Snapshot(controls_player);
        CHECK(live.walk_mode==defaults.walk_mode);
        CHECK(!std::memcmp(controls_player?live.native_profile:profile_live,expected_native,sizeof(expected_native)));
        CHECK(!std::memcmp(live.walk_binding[controls_device],defaults.walk_binding[controls_device],sizeof(defaults.walk_binding[0])));
        CHECK(!std::memcmp(live.hud_binding[controls_device],defaults.hud_binding[controls_device],sizeof(defaults.hud_binding[0])));
        CHECK(!std::memcmp(live.wheel_binding[controls_device],defaults.wheel_binding[controls_device],sizeof(defaults.wheel_binding[0])));
        CHECK(!std::memcmp(live.melee_wheel_binding[controls_device],defaults.melee_wheel_binding[controls_device],sizeof(defaults.melee_wheel_binding[0])));
        const auto unchanged=trial_controls::Snapshot(1-controls_player);
        CHECK(!std::memcmp(&other,&unchanged,sizeof(other)));
        (controls_player?trial_controls::second_controls:trial_controls::live_controls)=original;
        if(!controls_player)std::memcpy(profile_live,original_native,sizeof(original_native));
    }
    controls_device=controls_player=0;ControlsReadDraft();Settle();
    // Aim mode never enters binding capture, participates in saving/defaults,
    // and its separate scope input clears real conflicting bindings only.
    CHECK(ControlsAimMode(31)&&ControlsScopeZoom(32)&&ControlsSlots(31)==1);
    ControlsBegin(31,0);Settle();CHECK(controls_draft.aim_mode==1&&controls_capture_action<0);
    ControlsBegin(32,0);DrawFrame();Settle();source('S');CHECK(controls_conflict_action==19);Click(0);
    CHECK(controls_draft.scope_zoom[0][0]=='S'&&!controls_draft.keyboard[19][0]&&controls_draft.aim_mode==1);
    footer(0);CHECK(!ControlsDirty()&&trial_controls::live_controls.aim_mode==1);
    Click(control_hit(31));CHECK(controls_capture_action<0); // mode row, not capture
    const auto mode=controls_draft.aim_mode;
    keyboard_mode=0;frontend_events=64;DrawFrame();CHECK(controls_draft.aim_mode==mode);
    Key(ImGuiKey_RightArrow);CHECK(controls_draft.aim_mode!=mode);
    Key(ImGuiKey_LeftArrow);CHECK(controls_draft.aim_mode==mode);
    footer(2);CHECK(!controls_draft.aim_mode&&!controls_draft.scope_zoom[0][0]);footer(0);
    control_hit(0);
    // Both firearm directions capture independent slots, take part in conflict
    // replacement, save together and return to their own defaults.
    ControlsBegin(2,0);DrawFrame();Settle();source('B');
    ControlsBegin(29,1);DrawFrame();Settle();source('N');
    CHECK(controls_draft.keyboard[2][0]=='B'&&controls_draft.previous_firearm[1]=='N');
    CHECK(!trial_controls::live_controls.previous_firearm[1]);
    ControlsBegin(29,0);DrawFrame();Settle();source('B');CHECK(controls_conflict_action==2);Click(0);
    CHECK(!controls_draft.keyboard[2][0]&&controls_draft.previous_firearm[0]=='B'&&controls_draft.previous_firearm[1]=='N');
    footer(0);CHECK(!ControlsDirty()&&trial_controls::live_controls.previous_firearm[0]=='B');
    ControlsBegin(29,0);DrawFrame();Settle();trial_controls::capture.Sample(0,0,true);
    trial_controls::capture.Wheel(257);DrawFrame();Settle();CHECK(controls_draft.previous_firearm[0]==257);
    footer(2);const auto defaults=trial_controls::Defaults();
    CHECK(!std::memcmp(controls_draft.previous_firearm,defaults.previous_firearm,sizeof(defaults.previous_firearm)));
    CHECK(controls_draft.keyboard[2][0]==defaults.keyboard[2][0]);footer(0);CHECK(!ControlsDirty());
    // The first held opening input is ignored. A later fresh key edits only
    // the selected slot, with explicit conflict decisions before publication.
    Click(control_hit(0));CHECK(controls_capture_action==0);
    trial_controls::capture.Sample(VK_LBUTTON,0,true);DrawFrame();CHECK(controls_capture_action==0);
    source('S');CHECK(controls_conflict_action==19&&hits.size()==3);
    Click(2);CHECK(controls_capture_action<0&&!ControlsDirty());
    Click(control_hit(0));source('Z');CHECK(controls_draft.keyboard[0][0]=='Z'&&ControlsDirty());
    CHECK(trial_controls::live_controls.keyboard[0][0]=='R');
    ControlsBegin(28,0);DrawFrame();Settle();source(VK_MBUTTON);CHECK(controls_conflict_action==24);Click(1);
    CHECK(controls_draft.keyboard[0][1]==VK_MBUTTON&&controls_draft.keyboard[24][0]==VK_MBUTTON);
    const unsigned before=controls_applied;footer(0);CHECK(controls_applied==before+1&&!ControlsDirty());
    // Wheel capture is an event, not a held virtual key; it can bind normal
    // actions but not the hold-and-drag orders action.
    Click(control_hit(0));trial_controls::capture.Sample(0,0,true);trial_controls::capture.Wheel(256);DrawFrame();Settle();
    CHECK(controls_draft.keyboard[0][0]==256&&ControlsDirty());footer(1);CHECK(!ControlsDirty());
    control_hit(24);
    CHECK(ControlsAction(controls_scroll)==24);Click(1);CHECK(controls_capture_action==24);
    trial_controls::capture.Sample(0,0,true);trial_controls::capture.Wheel(257);DrawFrame();Settle();
    CHECK(controls_capture_action==24&&trial_controls::CaptureWaiting()&&!ControlsDirty());
    Key(ImGuiKey_Escape);Settle();CHECK(controls_capture_action<0&&PanelOpen());
    // Mouse-down on Cancel wins over that same raw left-button candidate.
    Click(1);auto cancel=hits[1];Move((cancel.a.x+cancel.b.x)/2,(cancel.a.y+cancel.b.y)/2);
    trial_controls::capture.Sample(0,0,true);trial_controls::capture.Sample(VK_LBUTTON,0,true);
    ImGui::GetIO().AddMouseButtonEvent(0,true);DrawFrame();
    CHECK(controls_capture_action<0&&!ControlsDirty());
    ImGui::GetIO().AddMouseButtonEvent(0,false);Settle();
    Click(control_hit(25));CHECK(controls_draft.spin_mode==1&&ControlsDirty());
    Click(control_hit(26));CHECK(controls_capture_action==26);source('P');
    CHECK(controls_draft.spin_binding[0][0]=='P');
    footer(1);CHECK(!ControlsDirty()); // Discard restores mode and button together.
    control_hit(27);
    CHECK(controls_draft.sensitivity==400);
    const auto slider=hits[1];const float slider_y=(slider.a.y+slider.b.y)*.5f;
    Move(418*output.width/640.f,slider_y);ImGui::GetIO().AddMouseButtonEvent(0,true);DrawFrame();
    CHECK(controls_draft.sensitivity==1&&ControlsDirty());
    Move(542*output.width/640.f,slider_y);DrawFrame();CHECK(controls_draft.sensitivity==1600);
    Move(418*output.width/640.f,slider_y);DrawFrame();ImGui::GetIO().AddMouseButtonEvent(0,false);Settle();
    CHECK(controls_draft.sensitivity==1);Key(ImGuiKey_LeftArrow);CHECK(controls_draft.sensitivity==1);
    Key(ImGuiKey_RightArrow);CHECK(controls_draft.sensitivity==2);
    Key(ImGuiKey_Tab);footer(0);CHECK(trial_controls::live_controls.sensitivity==2&&!ControlsDirty());
    control_hit(33);const unsigned stick_invert=profile_draft[1];
    CHECK(!controls_draft.invert_mouse);Click(1);
    CHECK(!controls_draft.invert_mouse&&controls_capture_action<0); // Label click selects; arrows/value edit.
    auto toggle_mouse=[&](){const auto row=hits[1];ClickPoint(row.b.x-35*float(output.width)/640,(row.a.y+row.b.y)/2);};
    toggle_mouse();
    CHECK(controls_draft.invert_mouse==1&&controls_capture_action<0&&profile_draft[1]==stick_invert);
    keyboard_mode=0;frontend_events=64;DrawFrame();CHECK(controls_draft.invert_mouse==1); // Clear binding does not clear a setting.
    footer(0);CHECK(trial_controls::live_controls.invert_mouse==1&&!ControlsDirty());
    footer(2);CHECK(!controls_draft.invert_mouse&&ControlsDirty());
    footer(1);CHECK(controls_draft.invert_mouse==1&&!ControlsDirty());
    control_hit(33);toggle_mouse();footer(0);CHECK(!trial_controls::live_controls.invert_mouse&&!ControlsDirty());
    control_hit(35);CHECK(ControlsZoomSensitivity(35));
    CHECK(controls_draft.zoom_sensitivity==100);
    auto zoom_slider=hits[1];const float zoom_y=(zoom_slider.a.y+zoom_slider.b.y)/2;
    Move(418*output.width/640.f,zoom_y);ImGui::GetIO().AddMouseButtonEvent(0,true);DrawFrame();
    CHECK(controls_draft.zoom_sensitivity==1&&controls_capture_action<0);
    Move(542*output.width/640.f,zoom_y);DrawFrame();CHECK(controls_draft.zoom_sensitivity==200);
    ImGui::GetIO().AddMouseButtonEvent(0,false);Settle();Key(ImGuiKey_LeftArrow);
    CHECK(controls_draft.zoom_sensitivity==199);
    keyboard_mode=0;frontend_events=64;DrawFrame();CHECK(controls_draft.zoom_sensitivity==199);
    footer(0);CHECK(trial_controls::live_controls.zoom_sensitivity==199&&!ControlsDirty());
    footer(2);CHECK(controls_draft.zoom_sensitivity==100);footer(1);
    CHECK(controls_draft.zoom_sensitivity==199&&!ControlsDirty());
    // Device selection returns to the top. Controller sources are raw, and
    // Replace clears an overlapping source instead of silently invoking both.
    auto device=hits[0];ClickPoint(device.b.x-15*float(output.width)/640,(device.a.y+device.b.y)/2);
    CHECK(controls_device==1&&controls_scroll==0&&hits[1].name=="setting");
    Click(control_hit(0));source(8);CHECK(controls_conflict_action==7);Click(0);
    CHECK(controls_draft.controller[0][0]==8&&!controls_draft.controller[7][0]);
    fail_apply=true;footer(0);fail_apply=false;CHECK(ControlsDirty()&&trial_controls::live_controls.controller[0][0]==1);
    footer(0);CHECK(!ControlsDirty()&&trial_controls::live_controls.controller[0][0]==8);
    footer(2);CHECK(ControlsDirty()&&controls_draft.controller[0][0]==1);
    footer(1);CHECK(!ControlsDirty()&&controls_draft.controller[0][0]==8);
    footer(2);RightClick();CHECK(confirm_back&&PanelOpen());
    RightClick();CHECK(!confirm_back&&ControlsDirty());
    footer(3);CHECK(confirm_back);Click(1);CHECK(!PanelOpen());EmptyAction();
    // The redundant Game Options entry is gone; profile values live in Controls.
    Publish(options);CHECK(hits.size()==options.source.count+3);
    // Controller left/right reaches every footer action. It
    // never silently reuses a queued Confirm from the capture dialog.
    open();auto apply=hits[hits.size()-4];Move((apply.a.x+apply.b.x)/2,(apply.a.y+apply.b.y)/2);
    keyboard_mode=0;frontend_events=32;DrawFrame();keyboard_mode=0;frontend_events=4;DrawFrame();Settle();CHECK(message=="Changes discarded.");
    // Wheel and keyboard scroll one list; all rows remain reachable without page actions.
    scroll(-1);CHECK(controls_scroll==3);scroll(1);CHECK(controls_scroll==0);
    const auto bar=hits[hits.size()-5];
    Move((bar.a.x+bar.b.x)*.5f,bar.b.y-1);ImGui::GetIO().AddMouseButtonEvent(0,true);DrawFrame();
    CHECK(controls_scroll==ControlsCount()-8);
    Move((bar.a.x+bar.b.x)*.5f,bar.a.y+1);DrawFrame();CHECK(controls_scroll==0);
    ImGui::GetIO().AddMouseButtonEvent(0,false);Settle();
    Move(0,0);const auto binding=hits[control_hit(0)];ClickPoint(binding.a.x+2,binding.a.y+2);
    Key(ImGuiKey_Escape);Settle(); // Cancel capture, retaining row focus.
    for(unsigned i=0;i<ControlsCount()+8;++i)Key(ImGuiKey_DownArrow);
    CHECK(controls_scroll==ControlsCount()-8);
    footer(3);CHECK(!PanelOpen());EmptyAction();
    // Native edits commit only to the matching original Options profile snapshot.
    open();controls_device=1;ControlsReadDraft();Settle();const unsigned settings[]={1,1,1,0,1,75,35};
    std::memcpy(profile_draft,settings,sizeof(settings));CHECK(ControlsDirty());
    footer(0);CHECK(!ControlsDirty()&&!std::memcmp(profile_live,settings,sizeof(settings)));
    profile_draft[0]=0;footer(1);CHECK(profile_draft[0]==1&&!ControlsDirty());
    unsigned snapshot[7];std::memcpy(snapshot,profile_live,sizeof(snapshot));
    profile_draft[5]=80;CHECK(ControlsApply());
    unsigned stale[7];std::memcpy(stale,snapshot,sizeof(stale));stale[6]=40;
    CHECK(!TrialControlsProfile(stale,true)&&stale[5]==75); // A changed profile rejects a queued write.
    TrialControlsProfile(snapshot,true);ControlsReadDraft();Close();Settle();
    open();controls_device=1;controls_player=1;ControlsReadDraft();Settle();
    CHECK(ControlsCount()==45&&ControlsProfileStart()==34&&ControlsHealthPack(26));
    for(unsigned row=0;row<ControlsCount();++row)CHECK(!ControlsMixedInput(ControlsAction(row)));
    ControlsBegin(47,0);CHECK(!controls_draft.mixed_input&&!ControlsDirty()&&controls_capture_action<0);
    const auto first_profile=trial_controls::live_controls;
    CHECK(ControlsWalk(30)&&ControlsWalkMode(31)&&ControlsHud(32));
    ControlsBegin(31,1);CHECK(controls_draft.walk_mode==1&&controls_capture_action<0);
    ControlsBegin(30,0);DrawFrame();Settle();
    trial_controls::second_capture.Sample(0,0,true);trial_controls::second_capture.Sample(0,9,true);
    DrawFrame();Settle();if(controls_conflict_action>=0)Click(0);
    CHECK(controls_draft.walk_binding[1][0]==9);
    footer(1);CHECK(!controls_draft.walk_mode&&!controls_draft.walk_binding[1][0]);
    ControlsBegin(29,0);CHECK(controls_draft.zoom_sensitivity==99&&controls_capture_action<0);
    ControlsBegin(27,0);CHECK(controls_draft.aim_mode==1&&controls_capture_action<0);
    ControlsBegin(28,0);DrawFrame();Settle();
    trial_controls::second_capture.Sample(0,0,true);trial_controls::second_capture.Sample(0,12,true);
    DrawFrame();Settle();CHECK(controls_conflict_action==11);Click(0);
    CHECK(controls_draft.scope_zoom[1][0]==12&&!controls_draft.controller[11][0]);
    ControlsBegin(26,0);DrawFrame();Settle();
    trial_controls::second_capture.Sample(0,0,true);trial_controls::second_capture.Sample(0,8,true);
    DrawFrame();Settle();CHECK(controls_conflict_action==7);Click(0);
    CHECK(controls_draft.health_pack[1][0]==8&&!controls_draft.controller[7][0]);
    footer(0);CHECK(trial_controls::second_controls.health_pack[1][0]==8);
    CHECK(trial_controls::second_controls.zoom_sensitivity==99);
    CHECK(trial_controls::second_controls.aim_mode==1&&trial_controls::second_controls.scope_zoom[1][0]==12);
    CHECK(!std::memcmp(&first_profile,&trial_controls::live_controls,sizeof(first_profile)));
    Close();controls_player=controls_device=0;Settle();
    // Original Options Controls is intercepted only within the qualified hub.
    auto unrelated=options;unrelated.list_kind=1;++unrelated.source.epoch;
    Publish(unrelated);Click(0);auto action=Take();CHECK(action.kind==UC_HF_ACTIVATE&&!PanelOpen());
}
static void CheckPerPlayerSettings(){
    const auto saved_live=live;const auto first_controls=trial_controls::live_controls;
    const auto second_controls=trial_controls::second_controls;
    auto own=[](unsigned player){
        trial_coop::SetActive(true);trial_coop::ResetPauseOwner();
        trial_coop::pause_state.Sample(false,false);trial_coop::pause_state.Sample(player==0,player==1);
        trial_coop::pause_state.Consume(true);trial_coop::pause_state.Enter();
        CHECK(trial_coop::PauseOwner()==int(player));keyboard_mode=1;
        CHECK(xbox_KeyboardMode()==int(player==0));Move(0,0);
    };
    auto pad=[](unsigned buttons,unsigned confirm=0){
        TrialFrontendPad(0,0,0,0,0);DrawFrame();TrialFrontendPad(buttons,confirm,0,0,0);DrawFrame();
        TrialFrontendPad(0,0,0,0,0);Settle();Drain();
    };
    auto options=[](){auto f=MakeList(3);f.source.source_kind|=0x80000000u;return f;};
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}}){
        output=size;trial_language::active=size.width==1920?4:0;
        for(unsigned player:{0u,1u}){
            own(player);auto f=options();Publish(f);CHECK(frontend_active&&hits.size()==f.source.count+3);
            controls_player=1-player;controls_device=controls_player?1:0;
            // The ordinary controller Controls row opens the owned editor, not the original shared profile page.
            if(player)pad(0,255);else Click(0);
            CHECK(PanelOpen()&&settings_page==1&&settings_pause_player==int(player));
            CHECK(controls_player==player&&controls_device==player);
            const auto device=hits[0];ClickPoint(device.b.x-15*output.width/640.f,(device.a.y+device.b.y)/2);
            CHECK(controls_player==player&&controls_device==player);
            const auto partner=trial_controls::Snapshot(1-player);
            unsigned native_before[7],pending_before[7];
            std::memcpy(native_before,profile_live,sizeof(native_before));std::memcpy(pending_before,profile_pending,sizeof(pending_before));
            const bool apply_before=profile_apply;
            const unsigned binding=controls_draft.controller[0][0]==22?23:22;
            controls_draft.controller[0][0]=binding;
            if(player){CHECK(ControlsCount()==45);profile_draft[1]^=1;profile_draft[5]=23;}
            CHECK(ControlsDirty());fail_apply=true;CHECK(!ControlsApply());fail_apply=false;CHECK(ControlsDirty());
            CHECK(ControlsApply());
            if(player)CHECK(profile_apply==apply_before&&!std::memcmp(native_before,profile_live,sizeof(native_before))&&!std::memcmp(pending_before,profile_pending,sizeof(pending_before)));
            Settle();CHECK(!ControlsDirty());
            const auto current=trial_controls::Snapshot(player),unchanged=trial_controls::Snapshot(1-player);
            CHECK(current.controller[0][0]==binding);
            CHECK(!std::memcmp(&partner,&unchanged,sizeof(partner)));
            if(player)CHECK(current.native_profile[5]==23&&current.native_profile[1]==profile_draft[1]);
            profile_draft[5]=99;CHECK(ControlsDirty());ControlsReadDraft();CHECK(!ControlsDirty());
            Close();Settle();
            f=options();Publish(f);
            if(player){for(unsigned i=0;i<f.source.count;++i)pad(2);pad(0,255);}else Click(f.source.count);
            CHECK(PanelOpen()&&settings_page==0&&settings_player==player&&settings_pause_player==int(player));
            const auto other=trial_graphics::Snapshot(1-player),before=trial_graphics::Snapshot(player);
            draft.fov=player?85:65;draft.weapon_fov=player?135:110;
            const auto target=draft;CHECK(Dirty()||before.fov==target.fov);
            fail_apply=true;CHECK(!Apply());fail_apply=false;
            CHECK(trial_graphics::Snapshot(player).fov==before.fov&&trial_graphics::Snapshot(player).weapon_fov==before.weapon_fov);
            CHECK(Apply()&&!Dirty());CHECK(trial_graphics::Snapshot(player).fov==target.fov);
            CHECK(trial_graphics::Snapshot(1-player).fov==other.fov&&trial_graphics::Snapshot(1-player).weapon_fov==other.weapon_fov);
            draft.fov=40;ReadDraft();CHECK(!Dirty()&&draft.fov==target.fov);
            // Resume revokes an unsaved panel before it can affect the next player's settings.
            draft.fov=90;trial_coop::ResetPauseOwner();DrawFrame();CHECK(!PanelOpen());
            CHECK(trial_graphics::Snapshot(player).fov==target.fov);Drain();
        }
    }
    trial_coop::Reset();trial_coop::ResetPauseOwner();keyboard_mode=1;trial_language::active=0;
    // A remembered P2 selection in the main menu must not leak into single-player pause.
    controls_player=controls_device=1;Publish(options());Click(0);CHECK(controls_player==0&&controls_device==0);Close();
    controls_player=controls_device=0;settings_player=0;settings_pause_player=-1;
    trial_controls::live_controls=first_controls;trial_controls::second_controls=second_controls;live=saved_live;
    TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);Settle();Drain();
    std::puts("PASS owned pause Controls/Graphics: normal controller entry, independent apply/discard/failed save, locked player and stale-panel revocation");
}
static void CheckOwnedPauseNavigation(){
    auto pad=[](unsigned buttons=0,unsigned confirm=0,unsigned back=0){
        TrialFrontendPad(0,0,0,0,0);DrawFrame();TrialFrontendPad(buttons,confirm,back,0,0);DrawFrame();
        TrialFrontendPad(0,0,0,0,0);Settle();
    };
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}}){
        output=size;trial_language::active=size.width==1920?4:0;Move(0,0);
        trial_coop::SetActive(true);trial_coop::ResetPauseOwner();
        trial_coop::pause_state.Sample(false,false);trial_coop::pause_state.Sample(false,true);
        trial_coop::pause_state.Consume(true);trial_coop::pause_state.Enter();
        CHECK(trial_coop::PauseOwner()==1&&!xbox_KeyboardMode());
        auto f=MakeList(2);Publish(f);CHECK(frontend_active&&hits.size()==5);
        CHECK(TrialFrontendOwns(f.source.owner,UC_HF_LIST));
        pad(2);auto a=Take();CHECK(a.kind==UC_HF_SELECT&&a.index==1);
        pad(0,255);a=Take();CHECK(a.kind==UC_HF_ACTIVATE&&a.index==1);
        pad(2);a=Take();CHECK(a.kind==UC_HF_SELECT&&a.index==2);
        pad(0,255);a=Take();CHECK(a.kind==UC_HF_ACTIVATE&&a.index==2);
        for(uint32_t callback:{0x2672a0u,0x267330u,0x267400u}){
            auto modal=MakeList(2);modal.list_kind=0;modal.source.kind=UC_HF_DIALOG;modal.source.count=2;
            modal.source.selected=1;modal.pause_dialog=true;modal.source.rows[0].callback=callback;modal.source.rows[1].callback=0x284310;
            std::strcpy(modal.dialog_message,"You will lose your progress, are you sure?");
            Publish(modal);CHECK(frontend_active&&hits.size()==2);
            pad(0,255);a=Take();CHECK(a.kind==UC_HF_ACTIVATE&&a.index==1);
            pad(1);pad(0,255);a=Take();CHECK(a.kind==UC_HF_ACTIVATE&&a.index==0);
            pad(0,0,255);a=Take();CHECK(a.kind==UC_HF_BACK);
        }
        auto objectives=MakeList(2);objectives.list_kind=0;objectives.source.kind=UC_HF_OBJECTIVES;
        objectives.source.count=1;objectives.source.rows[0].row=objectives.source.owner;objectives.source.back_action=0x17;
        Publish(objectives);CHECK(frontend_active&&hits.size()==3);
        pad(2);a=Take();CHECK(a.kind==UC_HF_RIGHT);
        pad(1);a=Take();CHECK(a.kind==UC_HF_LEFT);
        pad(0,0,255);a=Take();CHECK(a.kind==UC_HF_BACK);
        Publish(f);pad(0,0,255);a=Take();CHECK(a.kind==UC_HF_BACK);
        trial_coop::ResetPauseOwner();trial_coop::Reset();
    }
    keyboard_mode=1;trial_language::active=0;TrialFrontendPublish({});Settle();Drain();
    std::puts("PASS P2 controller Pause: navigation/activation, all restart/quit confirmations, objectives and Back at three resolutions");
}
static void CheckLanguage(const TrialFrontendFrame& options){
    trial_language::selected=trial_language::active=0;
    auto open=[&](){Publish(options);CheckStrip(options.source.count+3);Click(options.source.count+1);
        CHECK(PanelOpen()&&settings_page==2&&hits.size()==4);EmptyAction();};
    auto change=[&](){const auto r=hits[0];ClickPoint(r.b.x-15*float(output.width)/640,(r.a.y+r.b.y)/2);};
    open();CHECK(!LanguageDirty());change();CHECK(language_draft==1&&LanguageDirty()&&trial_language::Snapshot()==0);
    Click(2);CHECK(!LanguageDirty()&&language_draft==0);change();
    fail_apply=true;Click(1);fail_apply=false;
    CHECK(LanguageDirty()&&trial_language::Snapshot()==0&&message=="Could not save language.");
    Click(1);CHECK(!LanguageDirty()&&trial_language::Snapshot()==1&&trial_language::active==0&&trial_language::PendingRestart());
    CHECK(message.find("Restart")!=std::string::npos);
    change();Click(3);CHECK(confirm_back&&hits.size()==3);Click(2);CHECK(!confirm_back&&LanguageDirty());
    RightClick();CHECK(confirm_back);Click(1);CHECK(!PanelOpen()&&trial_language::Snapshot()==1);EmptyAction();
    // A held opening Enter must not cycle the language or save it.
    Publish(options);auto row=hits[options.source.count+1];Move((row.a.x+row.b.x)/2,(row.a.y+row.b.y)/2);
    const auto saves=trial_language::saves;
    KeyEvent(ImGuiKey_Enter,true);DrawFrame();Settle();
    CHECK(PanelOpen()&&language_draft==1&&trial_language::saves==saves&&!LanguageDirty());
    KeyEvent(ImGuiKey_Enter,false);Settle();
    // Actual controller producer: separate directions/confirm navigate the
    // language choice and Apply; the saved language is still next-boot only.
    auto pad=[&](uint32_t buttons,uint8_t a=0,uint8_t b=0){
        TrialFrontendPad(0,0,0,0,0);DrawFrame();TrialFrontendPad(buttons,a,b,0,0);DrawFrame();
        TrialFrontendPad(0,0,0,0,0);Settle();};
    pad(8);CHECK(language_draft==2&&LanguageDirty());pad(2);pad(0,255);
    CHECK(trial_language::Snapshot()==2&&trial_language::active==0&&!LanguageDirty());
    pad(0,0,255);CHECK(!PanelOpen());EmptyAction();
    // Restart notice survives reopening; switching back to the boot language
    // clears it after Apply. Paused Options uses this same ownership path.
    auto paused=options;paused.source.source_kind|=0x80000000u;++paused.source.epoch;
    Publish(paused);Click(paused.source.count+1);CHECK(PanelOpen()&&settings_page==2&&trial_language::PendingRestart());
    change();change();change();CHECK(language_draft==0);Click(1);CHECK(!trial_language::PendingRestart());
    trial_language::choices.push_back({1133320416,"Portugu\xc3\xaas (Brasil)"});
    Click(3);CHECK(!PanelOpen());open();
    pad(4);CHECK(language_draft==1133320416&&LanguageDirty());
    CHECK(std::find(menu_text.begin(),menu_text.end(),"Portugu\xc3\xaas (Brasil)")!=menu_text.end());
    Click(1);CHECK(!LanguageDirty()&&trial_language::Snapshot()==1133320416&&trial_language::PendingRestart());
    change();CHECK(language_draft==0&&LanguageDirty());Click(1);CHECK(!trial_language::PendingRestart());
    trial_language::choices.pop_back();
    change();RightClick();CHECK(confirm_back);Click(0);CHECK(!PanelOpen()&&trial_language::Snapshot()==1);
    EmptyAction();
}
static void CheckQuit(const TrialFrontendFrame& main){
    const auto before=quit_posts;
    auto open=[&]{Publish(main);Click(main.source.count+1);CHECK(quit_open&&!quit_submitted&&quit_selection==1);CheckStrip(2);EmptyAction();};
    auto cancelled=[&]{Settle();CHECK(!quit_open&&quit_posts==before);CheckStrip(main.source.count+2);EmptyAction();
        CHECK(frontend.source.owner==main.source.owner&&frontend.source.screen==main.source.screen&&frontend.source.epoch==main.source.epoch);};
    open();Click(1);cancelled();
    for(auto key:{ImGuiKey_Escape,ImGuiKey_Q}){open();Key(key);cancelled();}
    open();ImGui::GetIO().AddMouseButtonEvent(1,true);DrawFrame();cancelled();
    // A held closing button cannot also back out of the underlying main menu.
    ImGui::GetIO().AddMouseButtonEvent(1,false);Settle();EmptyAction();
    open();TrialFrontendPad(0,0,0,0,0);TrialFrontendPad(0,0,255,0,0);DrawFrame();cancelled();
    TrialFrontendPad(0,0,255,0,0);Settle();EmptyAction();TrialFrontendPad(0,0,0,0,0);

    // Keyboard activation reaches the extra row; its opening Enter is held
    // through multiple modal frames without accepting the default No or Yes.
    Publish(main);auto quit=hits.back();Move((quit.a.x+quit.b.x)/2,(quit.a.y+quit.b.y)/2);
    KeyEvent(ImGuiKey_Enter,true);DrawFrame();CHECK(quit_open);Settle();
    CHECK(quit_open&&quit_selection==1&&quit_posts==before);EmptyAction();
    KeyEvent(ImGuiKey_Enter,false);Settle();Key(ImGuiKey_Enter);cancelled();

    // Production posts the app's clean WM_CLOSE request once, only after Yes.
    open();fail_quit_post=true;Click(0);fail_quit_post=false;CHECK(quit_open&&!quit_submitted&&quit_posts==before);
    Click(0);CHECK(quit_open&&quit_submitted&&quit_posts==before+1);Settle();Key(ImGuiKey_Enter);CHECK(quit_posts==before+1);
    CloseQuit();Settle();
    Publish(main);Click(main.source.count+1);Key(ImGuiKey_LeftArrow);CHECK(quit_selection==0);
    Key(ImGuiKey_Space);CHECK(quit_submitted&&quit_posts==before+2);CloseQuit();Settle();
    keyboard_mode=0;Publish(main);CHECK(hits.size()==main.source.count+2&&TrialFrontendOwns(main.source.owner,UC_HF_LIST));
    TrialFrontendPad(0,0,0,0,0);TrialFrontendPad(0x200,0,0,0,0);DrawFrame();Settle();
    CHECK(!quit_open&&TrialGraphicsOpen()&&quit_posts==before+2);EmptyAction();
    TrialFrontendPad(0,0,0,0,0);keyboard_mode=1;Settle();

    // A confirmation belongs to one exact main-menu instance. A new screen
    // invalidates it, and the pause menu retains only its original Quit action.
    Publish(main);Click(main.source.count+1);auto replacement=main;++replacement.source.epoch;
    Publish(replacement);CHECK(!quit_open&&quit_posts==before+2);EmptyAction();
    auto pause=MakeList(2);Publish(pause);CheckStrip(pause.source.count);Click(pause.source.count-1);
    auto action=Take();CHECK(action.kind==UC_HF_ACTIVATE&&action.index==pause.source.count-1&&!quit_open);
}
static void CheckCheats(){
    const bool available=trial_coop::Available();
    auto pad=[](unsigned buttons,unsigned confirm=0,unsigned back=0){
        TrialFrontendPad(0,0,0,0,0);DrawFrame();TrialFrontendPad(buttons,confirm,back,0,0);DrawFrame();
        TrialFrontendPad(0,0,0,0,0);Settle();
    };
    trial_coop::Reset();trial_coop::SetAvailable(false);trial_coop::ResetPauseOwner();
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}}){
        output=size;trial_language::active=size.width==1920?4:0;
        for(int device:{0,1}){
            keyboard_mode=device;Move(0,0);trial_cheats::state={1,0,true,false};
            auto f=MakeList(1);Publish(f);CHECK(hits.size()==f.source.count+2);
            auto open=[&]{
                if(device)Click(f.source.count);
                else{
                    ++f.source.epoch;Publish(f);
                    for(unsigned i=0;i<f.source.count;++i){
                        pad(2);UcHybridFrontendAction selected{};
                        if(TrialFrontendTakeAction(selected))CHECK(selected.kind==UC_HF_SELECT&&selected.index<f.source.count);
                    }
                    pad(0,255);
                }
                CHECK(PanelOpen()&&settings_page==3&&settings_pause_player==-1);
            };
            open();CHECK(hits.size()==trial_cheats::Count+1);EmptyAction();
            if(device){
                Click(0);CHECK(trial_cheats::state.enabled==1);
                Key(ImGuiKey_Enter);CHECK(!trial_cheats::state.enabled);
                Key(ImGuiKey_DownArrow);Key(ImGuiKey_Space);CHECK(trial_cheats::state.enabled==2);
                Key(ImGuiKey_RightArrow);CHECK(!trial_cheats::state.enabled);
            }
            const auto before=trial_cheats::requests;
            for(unsigned i=0;i<trial_cheats::Count;++i){
                if(device){const auto r=hits[i];ClickPoint(r.a.x+390*size.width/640.f,(r.a.y+r.b.y)/2);}
                else{if(i)pad(2);pad(8);}
                CHECK(trial_cheats::state.enabled&(1u<<i));
                if(device)Key(ImGuiKey_LeftArrow);else pad(4);
                CHECK(!(trial_cheats::state.enabled&(1u<<i)));
            }
            CHECK(trial_cheats::requests==before+2*trial_cheats::Count);EmptyAction();
            trial_cheats::state.pending=true;Key(ImGuiKey_RightArrow);pad(8);
            CHECK(trial_cheats::requests==before+2*trial_cheats::Count);
            trial_cheats::state.pending=false;trial_cheats::state.valid=false;
            DrawFrame();CHECK(!PanelOpen());Settle();open();pad(8);
            CHECK(trial_cheats::requests==before+2*trial_cheats::Count);
            trial_cheats::state.valid=true;DrawFrame();++trial_cheats::state.identity;DrawFrame();CHECK(!PanelOpen());Settle();
            open();if(device)RightClick();else pad(0,0,255);CHECK(!PanelOpen());EmptyAction();
            open();++f.source.epoch;Publish(f);CHECK(!PanelOpen());
            open();auto transition=f;transition.source.source_kind|=UC_HF_TRANSITION;
            TrialFrontendPublish(transition);DrawFrame();CHECK(!PanelOpen());EmptyAction();Close();
        }
    }
    // No pause-menu cheat entry, Y shortcut or stale request for any owner.
    for(int player:{-1,0,1}){
        trial_coop::Reset();trial_coop::ResetPauseOwner();keyboard_mode=player!=1;
        if(player>=0){trial_coop::SetActive(true);trial_coop::pause_state.Sample(false,false);
            trial_coop::pause_state.Sample(player==0,player==1);trial_coop::pause_state.Consume(true);trial_coop::pause_state.Enter();}
        auto f=MakeList(2);Publish(f);CHECK(hits.size()==f.source.count);pad(0x200);CHECK(!PanelOpen());EmptyAction();
        // Original Controller help has no host menu context; stale snapshots must still hide.
        TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);
        health_status[0]=health_status[1]={1,3,true,true};coop_presentation=1;DrawFrame();
        if(player>=0)CHECK(!ImGui::FindWindowByName("Stored health packs")->Active&&revive_records.empty());
        health_status[0]=health_status[1]={};
    }
    trial_coop::Reset();trial_coop::SetAvailable(available);trial_coop::ResetPauseOwner();coop_presentation=0;trial_language::active=0;keyboard_mode=1;
    TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);Settle();
    std::puts("PASS main-menu Cheats: mouse/controller toggles, stale guards, no pause entry/Y shortcut, hidden paused health HUD");
}
static void CheckPauseConfirmation(uint32_t callback=0x267400){
    const auto before=quit_posts;
    auto f=MakeList(2);f.list_kind=0;f.source.kind=UC_HF_DIALOG;f.source.count=2;
    f.source.owner=0x7800;f.source.selected=1;f.source.back_action=0x17;f.pause_dialog=true;
    f.source.rows[0].callback=callback;f.source.rows[1].callback=0x284310;
    std::strcpy(f.labels[0],"Yes");std::strcpy(f.labels[1],"No");
    std::strcpy(f.dialog_message,"You will lose your progress, are you sure?");
    CHECK(TrialFrontendSupported(f));
    KeyEvent(ImGuiKey_Enter,true);Publish(f);CheckStrip(2);EmptyAction();
    CHECK(hits[0].a.x==48.f*output.width/640.f&&hits[0].b.x==432.f*output.width/640.f);
    CHECK(hits[1].a.y>hits[0].a.y);
    for(unsigned i=0;i<4;++i){TrialFrontendPublish(f);DrawFrame();EmptyAction();}
    KeyEvent(ImGuiKey_Enter,false);Settle();Move(0,0);
    Key(ImGuiKey_Enter);auto a=Take();CHECK(a.kind==UC_HF_ACTIVATE&&a.index==1);
    Click(0);a=Take();CHECK(a.kind==UC_HF_ACTIVATE&&a.index==0&&a.owner==f.source.owner);
    Click(1);a=Take();CHECK(a.kind==UC_HF_ACTIVATE&&a.index==1);
    for(auto key:{ImGuiKey_Escape,ImGuiKey_Q}){Key(key);a=Take();CHECK(a.kind==UC_HF_BACK);}
    RightClick();a=Take();CHECK(a.kind==UC_HF_BACK);
    ++f.source.epoch;Publish(f);Move(0,0);Key(ImGuiKey_UpArrow);Key(ImGuiKey_Space);
    a=Take();CHECK(a.kind==UC_HF_ACTIVATE&&a.index==0);
    // Retain the paused scene: no opaque cover is allowed over its content.
    CheckPanelShade(112);CHECK(quit_posts==before);
    // Switching devices relinquishes the native modal, including queued Yes.
    FrontendAction(f,UC_HF_ACTIVATE,0);keyboard_mode=0;Publish(f);
    CHECK(hits.empty()&&!frontend_presentation.visible&&!TrialFrontendOwns(f.source.owner,UC_HF_DIALOG));EmptyAction();
    keyboard_mode=1;++f.source.epoch;Publish(f);CheckStrip(2);
    auto invalid=f;invalid.source.rows[0].callback=0x267331;
    CHECK(!TrialFrontendSupported(invalid));
    invalid=f;invalid.source.source_kind=0;CHECK(!TrialFrontendSupported(invalid));
    invalid=f;invalid.dialog_message[0]=0;CHECK(!TrialFrontendSupported(invalid));
    CheckVisualHandoff(f);CHECK(quit_posts==before);
}
static void CheckSize(unsigned width,unsigned height){
    std::memset(profile_live,0,sizeof(profile_live));profile_apply=false;
    output={width,height};live={};Close();TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);Settle();
    auto failed=MakeList(7);Publish(failed);CheckStrip(3);
    CheckPanelShade(0);
    for(unsigned i=0;i<3;++i){Click(i);auto selected=Take();CHECK(selected.kind==UC_HF_ACTIVATE&&selected.index==i&&selected.row==failed.source.rows[i].row);}
    keyboard_mode=0;Publish(failed);CHECK(hits.empty());keyboard_mode=1;
    CheckVisualHandoff(failed);
    auto main=MakeList(1);Publish(main);CheckStrip(6);CHECK(ImGui::GetDrawData()->TotalVtxCount>100);
    CheckPanelShade(168);
    Click(2);auto action=Take();CHECK(action.kind==UC_HF_ACTIVATE&&action.index==2&&action.row==main.source.rows[2].row);
    main.source.rows[1].enabled=0;++main.source.epoch;Publish(main);Click(1);EmptyAction();

    // Escape still held from gameplay must not immediately choose a pause item.
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape,true);auto pause=MakeList(2);Publish(pause);
    CheckStrip(5);DrawFrame();EmptyAction();CheckPanelShade(112);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape,false);Settle();EmptyAction();Key(ImGuiKey_Escape);
    action=Take();CHECK(action.kind==UC_HF_BACK);
    Publish(pause);Click(0);action=Take();CHECK(action.kind==UC_HF_ACTIVATE&&action.index==0);

    // Settings edit only the draft until Apply; Back keeps the same draft behind
    // the unsaved-changes confirmation, while Discard leaves live values alone.
    auto options=MakeList(3);OpenGraphics(options);CheckGraphicsScrolling();unsigned before=applied;ChangeSetting(3);CHECK(Dirty());CHECK(live.settings.render_percent==100);
    sample_support=2|(1u<<4);ChangeSetting(9);CHECK(draft.msaa==4&&live.msaa==1);
    sample_support=2|(1u<<2)|(1u<<4);
    Click(23);CHECK(applied==before+1&&live.settings.render_percent==125&&live.msaa==4&&!Dirty());
    ChangeSetting(10);ChangeSetting(13);ChangeSetting(13);
    CHECK(!draft.scenery&&!draft.characters&&draft.character_quality==0&&draft.ragdolls==2&&Dirty());
    CHECK(live.scenery&&live.characters&&live.character_quality==0&&live.ragdolls==0);
    CheckGraphicsHits();CHECK(draft.ragdolls==2);Click(23);
    CHECK(applied==before+2&&!live.scenery&&!live.characters&&live.character_quality==0&&live.ragdolls==2&&!Dirty());
    for(unsigned preset=1;preset<=4;++preset) {
        ChangeSetting(10);CHECK(trial_graphics::LightingPreset(draft)==preset%4);
        CHECK(trial_graphics::LightingPreset(live)==0);
    }
    CHECK(!Dirty());
    ChangeSetting(13);CHECK(Dirty());Click(24);CHECK(!Dirty()&&draft.ragdolls==2);
    // The shared convulsion toggle uses the same transactional Apply policy.
    CHECK(draft.death_convulsions&&live.death_convulsions);
    ChangeSetting(14);CHECK(!draft.death_convulsions&&live.death_convulsions&&Dirty());
    fail_apply=true;Click(23);fail_apply=false;CHECK(Dirty()&&live.death_convulsions);
    Click(24);CHECK(draft.death_convulsions&&!Dirty());
    ChangeSetting(14);Click(23);CHECK(!live.death_convulsions&&!Dirty());
    ChangeSetting(14);Click(23);CHECK(live.death_convulsions&&!Dirty());
    CHECK(draft.gameplay_blur&&live.gameplay_blur);
    ChangeSetting(21);CHECK(!draft.gameplay_blur&&live.gameplay_blur&&Dirty());
    fail_apply=true;Click(23);fail_apply=false;CHECK(Dirty()&&live.gameplay_blur);
    Click(24);CHECK(draft.gameplay_blur&&!Dirty());
    ChangeSetting(21);Click(23);CHECK(!live.gameplay_blur&&!Dirty());
    ChangeSetting(21);Click(23);CHECK(live.gameplay_blur&&!Dirty());
    CHECK(draft.first_person_body&&live.first_person_body);
    ChangeSetting(11);CHECK(!draft.first_person_body&&live.first_person_body&&Dirty());
    fail_apply=true;Click(23);fail_apply=false;CHECK(Dirty()&&live.first_person_body);
    Click(24);CHECK(draft.first_person_body&&!Dirty());
    ChangeSetting(11);Click(23);CHECK(!live.first_person_body&&!Dirty());
    ChangeSetting(11);Click(23);CHECK(live.first_person_body&&!Dirty());
    CHECK(!draft.iron_sights&&!live.iron_sights);
    ChangeSetting(12);CHECK(draft.iron_sights&&!live.iron_sights&&Dirty());
    fail_apply=true;Click(23);fail_apply=false;CHECK(Dirty()&&!live.iron_sights);
    Click(24);CHECK(!draft.iron_sights&&!Dirty());
    ChangeSetting(12);Click(23);CHECK(live.iron_sights&&!Dirty());
    CHECK(trial_graphics::Snapshot(1-settings_player).iron_sights);
    ChangeSetting(12);Click(23);CHECK(!live.iron_sights&&!Dirty());
    CHECK(draft.frame_ghosting&&live.frame_ghosting);
    ChangeSetting(22);CHECK(!draft.frame_ghosting&&live.frame_ghosting&&Dirty());
    fail_apply=true;Click(23);fail_apply=false;CHECK(Dirty()&&live.frame_ghosting&&live.gameplay_blur);
    Click(24);CHECK(draft.frame_ghosting&&!Dirty());
    for(bool gameplay:{false,true})for(bool ghosting:{false,true}){
        const auto previous=live;
        if(draft.gameplay_blur!=gameplay)ChangeSetting(21);
        if(draft.frame_ghosting!=ghosting)ChangeSetting(22);
        CHECK(draft.gameplay_blur==gameplay&&draft.frame_ghosting==ghosting&&Dirty());
        CHECK(live.gameplay_blur==previous.gameplay_blur&&live.frame_ghosting==previous.frame_ghosting);
        Click(23);CHECK(live.gameplay_blur==gameplay&&live.frame_ghosting==ghosting&&!Dirty());
        CHECK(trial_graphics::Snapshot(1-settings_player).gameplay_blur==gameplay);
        CHECK(trial_graphics::Snapshot(1-settings_player).frame_ghosting==ghosting);
    }
    ChangeSetting(15);CHECK(draft.fov!=53&&live.fov==53&&Dirty());
    // Both real tracks drag/clamp without touching committed settings before Apply.
    auto drag=[&](unsigned row,float start,float end){
        const auto hit=reticle_page?hits[row]:GraphicsHit(row);const float y=(hit.a.y+hit.b.y)*.5f;
        Move(start*width/640.f,y);ImGui::GetIO().AddMouseButtonEvent(0,true);DrawFrame();
        Move(end*width/640.f,y);DrawFrame();
        ImGui::GetIO().AddMouseButtonEvent(0,false);Settle();
    };
    drag(15,470,600);CHECK(draft.fov==90&&live.fov==53);
    drag(15,470,300);CHECK(draft.fov==40&&live.fov==53);
    drag(15,470,492.4f);CHECK(draft.fov==70&&live.fov==53);
    CHECK(draft.reticle_scale==100&&live.reticle_scale==100);
    ChangeSetting(17);CHECK(reticle_page&&hits.size()==6);
    drag(0,470,600);CHECK(draft.reticle_scale==200&&live.reticle_scale==100);
    drag(0,470,300);CHECK(draft.reticle_scale==50&&live.reticle_scale==100);
    drag(0,470,500.67f);CHECK(draft.reticle_scale==150&&live.reticle_scale==100);
    Key(ImGuiKey_LeftArrow);CHECK(draft.reticle_scale==145&&live.reticle_scale==100);
    Key(ImGuiKey_RightArrow);CHECK(draft.reticle_scale==150);
    // A key pressed while releasing a drag still applies exactly one step.
    const auto reticle_hit=hits[0];const float reticle_y=(reticle_hit.a.y+reticle_hit.b.y)*.5f;
    Move(500.67f*width/640.f,reticle_y);ImGui::GetIO().AddMouseButtonEvent(0,true);DrawFrame();
    CHECK(draft.reticle_scale==150);
    ImGui::GetIO().AddMouseButtonEvent(0,false);KeyEvent(ImGuiKey_LeftArrow,true);DrawFrame();
    KeyEvent(ImGuiKey_LeftArrow,false);Settle();CHECK(draft.reticle_scale==145);
    Key(ImGuiKey_RightArrow);CHECK(draft.reticle_scale==150);
    RightClick();CHECK(!reticle_page&&PanelOpen());
    Click(23);CHECK(live.fov==70&&live.reticle_scale==150&&!Dirty());
    ChangeSetting(17);ChangeSetting(0);CHECK(draft.reticle_scale==155&&live.reticle_scale==150&&Dirty());
    RightClick();CHECK(!reticle_page&&PanelOpen());
    Click(25);CHECK(confirm_back);Click(2);CHECK(PanelOpen()&&Dirty());
    Click(24);CHECK(draft.reticle_scale==150&&live.reticle_scale==150&&!Dirty());
    // Weapon FOV is independent of the world camera, with the same Apply policy.
    CHECK(draft.weapon_fov==100&&live.weapon_fov==100);
    drag(18,470,600);CHECK(draft.weapon_fov==150&&live.weapon_fov==100&&draft.fov==70);
    drag(18,470,300);CHECK(draft.weapon_fov==50&&live.weapon_fov==100&&draft.fov==70);
    drag(18,470,511);CHECK(draft.weapon_fov==125&&live.weapon_fov==100);
    fail_apply=true;Click(23);fail_apply=false;CHECK(Dirty()&&live.weapon_fov==100);
    Click(24);CHECK(!Dirty()&&draft.weapon_fov==100);
    ChangeSetting(18);CHECK(draft.weapon_fov==105&&Dirty());Click(25);CHECK(confirm_back);
    Click(2);CHECK(PanelOpen()&&Dirty());Click(23);
    CHECK(live.weapon_fov==105&&live.fov==70&&!Dirty());
    // Movie scaling follows the same staged Apply, failure and Discard policy.
    CHECK(draft.fmv_scale==0&&live.fmv_scale==0);
    ChangeSetting(20);CHECK(draft.fmv_scale==1&&live.fmv_scale==0&&Dirty());
    Key(ImGuiKey_LeftArrow);CHECK(draft.fmv_scale==0&&!Dirty());
    Key(ImGuiKey_RightArrow);CHECK(draft.fmv_scale==1&&live.fmv_scale==0&&Dirty());
    fail_apply=true;Click(23);fail_apply=false;CHECK(Dirty()&&live.fmv_scale==0);
    Click(24);CHECK(!Dirty()&&draft.fmv_scale==0);
    ChangeSetting(20);Click(25);CHECK(confirm_back);Click(2);CHECK(PanelOpen()&&Dirty());
    Click(23);CHECK(live.fmv_scale==1&&!Dirty());
    ChangeSetting(20);Click(24);CHECK(draft.fmv_scale==1&&live.fmv_scale==1&&!Dirty());
    ChangeSetting(20);CHECK(draft.fmv_scale==2&&live.fmv_scale==1&&Dirty());
    fail_apply=true;Click(23);fail_apply=false;CHECK(Dirty()&&live.fmv_scale==1);
    Click(23);CHECK(live.fmv_scale==2&&!Dirty());
    ChangeSetting(20);CHECK(draft.fmv_scale==0);Click(24);CHECK(draft.fmv_scale==2&&!Dirty());
    // HD changes use the same staged save/discard/back policy, including failures.
    CHECK(!live.hd_ui);ChangeSetting(16);CHECK(draft.hd_ui&&Dirty()&&!live.hd_ui);
    fail_apply=true;Click(23);fail_apply=false;CHECK(draft.hd_ui&&Dirty()&&!live.hd_ui);
    Click(24);CHECK(!draft.hd_ui&&!Dirty());
    ChangeSetting(16);Click(25);CHECK(confirm_back&&hits.size()==3);
    Click(2);CHECK(PanelOpen()&&draft.hd_ui&&Dirty());
    Click(25);Click(1);CHECK(!PanelOpen()&&!live.hd_ui);
    OpenGraphics(options);CHECK(!draft.hd_ui&&!Dirty());
    ChangeSetting(16);Click(23);CHECK(live.hd_ui&&!Dirty());
    ChangeSetting(16);Click(24);CHECK(live.hd_ui&&draft.hd_ui&&!Dirty());
    // One Fog control covers all four effective modes. Mouse edits stay in the
    // draft, and failed Apply rolls back the three compatible config keys.
    CHECK(TrialDistanceFog&&!TrialSmoothFog&&TrialFogDistanceMode==0);
    ChangeSetting(8);CHECK(draft_fog_mode==2&&!TrialSmoothFog&&Dirty());
    Click(24);CHECK(draft_fog_mode==1&&TrialDistanceFog&&!Dirty());
    ChangeSetting(8);Click(23);CHECK(TrialDistanceFog&&TrialFogDistanceMode==0&&TrialSmoothFog&&!Dirty());
    ChangeSetting(8);Click(23);CHECK(TrialDistanceFog&&TrialFogDistanceMode==1&&!TrialSmoothFog&&!Dirty());
    ChangeSetting(8);fail_apply=true;Click(23);fail_apply=false;
    CHECK(TrialDistanceFog&&TrialFogDistanceMode==1&&!TrialSmoothFog&&draft_fog_mode==0&&Dirty());
    Click(23);CHECK(!TrialDistanceFog&&TrialFogDistanceMode==0&&!TrialSmoothFog&&!Dirty());
    ChangeSetting(8);Click(23);CHECK(TrialDistanceFog&&TrialFogDistanceMode==0&&!TrialSmoothFog&&!Dirty());
    ChangeSetting(8);Click(25);CHECK(confirm_back&&hits.size()==3);
    Key(ImGuiKey_Escape);Settle();CHECK(!confirm_back&&PanelOpen()&&Dirty());CheckGraphicsHits();
    CHECK(draft_fog_mode==2&&!TrialSmoothFog);Click(24);CHECK(!Dirty());
    ChangeSetting(6);CHECK(Dirty()&&message.empty());Click(25);CHECK(confirm_back&&hits.size()==3);
    Key(ImGuiKey_Escape);Settle();CHECK(!confirm_back&&PanelOpen()&&Dirty());CheckGraphicsHits();
    Click(25);CHECK(confirm_back&&hits.size()==3);Click(1);CHECK(!PanelOpen());
    CHECK(live.settings.render_percent==125&&live.settings.fps_cap==60);CheckStrip(options.source.count+3);

    // A fresh controller Back reaches the open page; its held repeat cannot
    // immediately leave the parent menu after the page has closed.
    auto pause_options=MakeList(3);pause_options.source.source_kind=0x80000010u;
    OpenGraphics(pause_options);TrialFrontendPad(0,0,0,0,0);TrialFrontendPad(0,0,0,0,0);
    TrialFrontendPad(0,0,255,0,0);DrawFrame();CHECK(!PanelOpen());
    TrialFrontendPad(0,0,255,0,0);Settle();EmptyAction();
    TrialFrontendPad(0,0,0,0,0);TrialFrontendPad(0,0,255,0,0);DrawFrame();
    action=Take();CHECK(action.kind==UC_HF_BACK);TrialFrontendPad(0,0,0,0,0);

    // RMB has the same Back policy as Q/Escape, including dirty confirmation.
    OpenGraphics(options);ChangeSetting(3);RightClick();CHECK(confirm_back&&PanelOpen()&&Dirty());
    RightClick();CHECK(!confirm_back&&PanelOpen()&&Dirty());
    Click(23);CHECK(!Dirty());
    ImGui::GetIO().AddMouseButtonEvent(1,true);DrawFrame();CHECK(!PanelOpen());
    Settle();EmptyAction(); // held closing click cannot back out of Options too
    ImGui::GetIO().AddMouseButtonEvent(1,false);Settle();EmptyAction();
    RightClick();action=Take();CHECK(action.kind==UC_HF_BACK);
    for(const auto& page:{main,pause,options}){
        Publish(page);RightClick();action=Take();CHECK(action.kind==UC_HF_BACK);EmptyAction();
    }

    OpenGraphics(options);CHECK(!live.world_textures);trial_graphics::textures_available=false;ChangeSetting(19);CHECK(!draft.world_textures&&!Dirty());trial_graphics::textures_available=true;ChangeSetting(19);CHECK(draft.world_textures&&Dirty()&&!live.world_textures);
    Click(24);CHECK(!draft.world_textures&&!Dirty());ChangeSetting(19);Click(23);CHECK(live.world_textures&&!Dirty());Close();
    // Show all 17 unlocked slots in the recorded original order. The fixture
    // validates host hit regions/actions; original badge pixels are guest-owned.
    auto levels=MakeList(1);levels.list_kind=0;levels.source.kind=UC_HF_LEVELS;levels.source.count=17;levels.source.level_actions=3;
    for(unsigned i=0;i<17;++i){levels.source.rows[i].enabled=1;levels.source.rows[i].row=i;
        std::snprintf(levels.labels[i],sizeof(levels.labels[i]),"Mission %u",i+1);}
    Publish(levels);CHECK(hits.size()==21);
    for(unsigned i=0;i<17;++i){
        CHECK(hits[i].name=="level"&&hits[i].a.y>=93*height/480.f&&hits[i].b.y<=371*height/480.f);
        if(i)CHECK(hits[i-1].b.y<=hits[i].a.y+.1f);
    }
    Click(16);action=Take();CHECK(action.kind==UC_HF_ACTIVATE&&action.index==16&&action.row==16);
    Key(ImGuiKey_D);action=Take();CHECK(action.kind==UC_HF_DIFFICULTY);
    Key(ImGuiKey_R);action=Take();CHECK(action.kind==UC_HF_REWARDS);
    RightClick();action=Take();CHECK(action.kind==UC_HF_BACK);

    // Multiplayer keeps the campaign selector's pointer layout, but its own
    // nine maps and original setup callback; no campaign-only actions appear.
    auto multiplayer=levels;multiplayer.source.kind=TRIAL_HF_MULTILEVELS;
    multiplayer.source.count=9;multiplayer.source.selected=0;++multiplayer.source.epoch;
    Publish(multiplayer);CHECK(hits.size()==11);
    CheckMultiplayerHdToggle(multiplayer,multiplayer.labels[0]);
    for(unsigned i=0;i<9;++i){
        const auto bounds=TrialLevelBounds(i,9);
        CHECK(hits[i].name=="level"&&std::abs(hits[i].a.y-bounds.y*height/480.f)<.01f);
    }
    Click(8);action=Take();CHECK(action.kind==UC_HF_ACTIVATE&&action.index==8);
    Key(ImGuiKey_D);EmptyAction();Key(ImGuiKey_R);EmptyAction();
    RightClick();action=Take();CHECK(action.kind==UC_HF_BACK);
    Click(0);keyboard_mode=0;TrialFrontendPublish(multiplayer);DrawFrame();
    CHECK(!TrialFrontendOwns(multiplayer.source.owner,TRIAL_HF_MULTILEVELS)&&!frontend_presentation.visible&&hits.empty());EmptyAction();
    keyboard_mode=1;Publish(multiplayer);CHECK(TrialFrontendOwns(multiplayer.source.owner,TRIAL_HF_MULTILEVELS));
    Key(ImGuiKey_Enter);action=Take();CHECK(action.kind==UC_HF_ACTIVATE);
    auto invalid_multiplayer=multiplayer;invalid_multiplayer.source.count=10;
    CHECK(!TrialFrontendSupported(invalid_multiplayer));
    Publish(levels);

    // Transition publications revoke input immediately, while the last copied
    // footer keeps the original fading navigation strip from flashing through.
    Click(0);auto sliding=levels;sliding.source.source_kind|=UC_HF_TRANSITION;
    TrialFrontendPublish(sliding);DrawFrame();CHECK(hits.size()==21&&ImGui::GetDrawData()->TotalVtxCount>100);
    CHECK(!TrialFrontendOwns(levels.source.owner,UC_HF_LEVELS));EmptyAction();
    KeyEvent(ImGuiKey_Enter,true);Publish(levels);EmptyAction();
    KeyEvent(ImGuiKey_Enter,false);Settle();EmptyAction();
    Key(ImGuiKey_Enter);action=Take();CHECK(action.kind==UC_HF_ACTIVATE);

    // The actual Graphics UI must consume controller navigation and Apply.
    OpenGraphics(options);keyboard_mode=0;
    auto pad=[&](unsigned buttons,unsigned a=0,unsigned b=0){
        TrialFrontendPad(0,0,0,0,0);DrawFrame();TrialFrontendPad(buttons,a,b,0,0);DrawFrame();
        TrialFrontendPad(0,0,0,0,0);Settle();};
    // Select a known row with mouse once, then operate entirely by controller.
    Move(0,0);const auto fps_hit=GraphicsHit(7);ClickPoint(fps_hit.a.x+2,fps_hit.a.y+2);const bool old_fps=draft_fps;
    pad(8);CHECK(draft_fps!=old_fps);pad(4);CHECK(draft_fps==old_fps);
    for(unsigned i=0;i<11;++i)pad(2); // Display FPS -> Rendering quality's final row.
    pad(8);CHECK(!draft.death_convulsions&&live.death_convulsions&&Dirty());
    pad(4);CHECK(draft.death_convulsions);pad(2);pad(2);pad(2); // World FOV -> weapon FOV -> iron sights.
    pad(8);CHECK(draft.iron_sights&&!live.iron_sights&&Dirty());
    pad(4);CHECK(!draft.iron_sights);pad(2); // HD UI.
    const bool old_hd=live.hd_ui;pad(8);CHECK(draft.hd_ui!=old_hd&&live.hd_ui==old_hd&&Dirty());
    pad(2); // Reticle follows HD UI.
    const auto old_reticle=live.reticle_scale;pad(8);
    CHECK(reticle_page&&draft.reticle_scale==old_reticle);pad(8);
    CHECK(draft.reticle_scale==old_reticle+5&&live.reticle_scale==old_reticle&&Dirty());
    pad(4);CHECK(draft.reticle_scale==old_reticle);
    pad(0,0,255);CHECK(!reticle_page&&PanelOpen());
    pad(1);pad(1);pad(1); // Return through HD UI and iron sights to Weapon FOV.
    const auto old_weapon=live.weapon_fov;pad(8);
    CHECK(draft.weapon_fov==old_weapon+5&&live.weapon_fov==old_weapon&&Dirty());
    for(unsigned i=0;i<4;++i)pad(1);pad(8);CHECK(draft.world_textures!=live.world_textures);
    for(unsigned i=0;i<8;++i)pad(1);const auto old_fmv=live.fmv_scale;pad(8);
    CHECK(draft.fmv_scale!=old_fmv&&live.fmv_scale==old_fmv&&Dirty());
    for(unsigned i=0;i<17;++i)pad(2); // All groups, including first-person body -> pinned Apply.
    const auto saved=applied;pad(0,255);CHECK(applied==saved+1&&live.hd_ui!=old_hd&&!Dirty());
    pad(0,0,255);CHECK(!PanelOpen());EmptyAction();keyboard_mode=1;
    Publish(levels);pad(0x200);action=Take();CHECK(action.kind==UC_HF_DIFFICULTY);
    pad(0x100);action=Take();CHECK(action.kind==UC_HF_REWARDS);
    keyboard_mode=0;Publish(levels);CHECK(!TrialFrontendOwns(levels.source.owner,UC_HF_LEVELS));
    CHECK(!frontend_presentation.visible);DrawFrame();CHECK(hits.empty());
    auto controller_slide=levels;controller_slide.source.source_kind|=UC_HF_TRANSITION;
    Publish(controller_slide);CHECK(!frontend_presentation.visible);
    keyboard_mode=1;Publish(levels);CHECK(TrialFrontendOwns(levels.source.owner,UC_HF_LEVELS));
    auto rewards=MakeList(1);rewards.list_kind=0;rewards.source.kind=UC_HF_REWARD_BROWSER;rewards.source.count=55;
    for(unsigned i=0;i<55;++i){rewards.source.rows[i].row=0x4000+i*44;rewards.source.rows[i].enabled=1;
        std::snprintf(rewards.labels[i],sizeof(rewards.labels[i]),"Reward %u",i+1);}
    Publish(rewards);CHECK(hits.size()==12);Click(3);action=Take();CHECK(action.index==3&&action.kind==UC_HF_ACTIVATE);
    Click(11);action=Take();CHECK(action.kind==UC_HF_SELECT&&action.index==9);
    rewards.source.selected=54;++rewards.source.epoch;Publish(rewards);CHECK(hits.size()==4);Click(0);action=Take();CHECK(action.index==54);
    for(unsigned i=0;i<1;++i){const auto r=TrialLevelBounds(i,TrialRewardsPerPage);
        CHECK(std::abs(hits[i].a.x-r.x*width/640.f)<.01f&&std::abs(hits[i].a.y-r.y*height/480.f)<.01f);}
    RightClick();action=Take();CHECK(action.kind==UC_HF_BACK);
    keyboard_mode=0;Publish(rewards);CHECK(hits.empty()&&!frontend_presentation.visible);
    keyboard_mode=1;
    CheckControls(options);CheckLanguage(options);CheckProfilesAndName();CheckQuit(main);CheckPauseConfirmation();CheckPauseConfirmation(0x267330);CheckPauseConfirmation(0x2672A0);
    CheckVisualHandoff(main);CheckVisualHandoff(pause);CheckVisualHandoff(options);CheckVisualHandoff(levels);

    // A queued Graphics request must never attach to a newly switched screen.
    Publish(options);Click(options.source.count,false);CHECK(open_requested);
    TrialGraphicsMenuContext(0x800,0x9990,0x9994,3);DrawFrame();CHECK(!PanelOpen()&&hits.empty());
    // A settings overlay also relinquishes the outgoing scene immediately,
    // before a later context callback has published the new manager identity.
    OpenGraphics(options);auto moving_options=options;moving_options.source.source_kind|=UC_HF_TRANSITION;
    TrialFrontendPublish(moving_options);DrawFrame();CHECK(!PanelOpen()&&hits.size()==options.source.count+3);
    TrialFrontendPublish({});DrawFrame();CHECK(hits.empty()&&!TrialGraphicsOpen());
    // Render, effects, world/weapon FOV, FMV scaling, HD, four fog modes, RMB flow, controller Apply.
    CHECK(applied==before+26);
    std::printf("PASS %ux%u: menu strips, profile targets, typed names, 17 level hits, draft/apply/discard, release gates and stale screen revocation\n",width,height);
}
static void CheckHealthOptions(){
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}})
    for(int owner:{-2,-1,0,1}){
        output=size;trial_coop::Reset();trial_coop::ResetPauseOwner();keyboard_mode=owner==-2?0:1;
        if(owner>=0){
            trial_coop::SetActive(true);trial_coop::pause_state.Sample(false,false);
            trial_coop::pause_state.Sample(owner==0,owner==1);trial_coop::pause_state.Consume(true);trial_coop::pause_state.Enter();
        }
        TrialStoredHealthPacks=false;trial_health::Initialize();CHECK(!trial_health::enabled);
        TrialStoredHealthPacks=true;trial_health::Initialize();
        auto options=MakeList(3);if(owner>=0)options.source.source_kind|=0x80000000u;
        Publish(options);CHECK(hits.size()==options.source.count+3);
        CHECK(TrialFrontendOwns(options.source.owner,UC_HF_LIST));
        if(xbox_KeyboardMode())Click(options.source.count+2);
        else{
            auto pad=[](unsigned buttons,unsigned a=0){TrialFrontendPad(0,0,0,0,0);Settle();TrialFrontendPad(buttons,a,0,0,0);Settle();TrialFrontendPad(0,0,0,0,0);Settle();};
            Move(0,0);pad(1);pad(0,255); // first row -> last (Gameplay)
        }
        CHECK(PanelOpen()&&settings_page==4&&hits.size()==2);EmptyAction();
        const unsigned saved=app::audio_saves;
        auto row=hits[0];ClickPoint(row.b.x-5*size.width/640.f,(row.a.y+row.b.y)/2);
        CHECK(!trial_health::enabled&&!TrialStoredHealthPacks&&app::audio_saves==saved+1);
        app::fail_save=true;Key(ImGuiKey_RightArrow);app::fail_save=false;
        CHECK(!trial_health::enabled&&!TrialStoredHealthPacks&&!message.empty()&&app::audio_saves==saved+1);
        if(owner==0)Key(ImGuiKey_RightArrow);
        else{TrialFrontendPad(0,0,0,0,0);Settle();TrialFrontendPad(8,0,0,0,0);Settle();TrialFrontendPad(0,0,0,0,0);Settle();}
        CHECK(trial_health::enabled&&TrialStoredHealthPacks&&message.empty()&&app::audio_saves==saved+2);
        RightClick();CHECK(!PanelOpen());EmptyAction();
        CHECK(hits.size()==options.source.count+3);
        CHECK(trial_coop::PauseOwner()==(owner<0?-1:owner));
    }
    trial_coop::Reset();trial_coop::ResetPauseOwner();keyboard_mode=1;
    trial_language::active=4;CHECK(std::strcmp(trial_language::Ui("Stored health packs"),"Botiquines guardados")==0);trial_language::active=0;
    puts("health settings: saved On/Off, failed-save rollback, mouse/controller, both pause owners, 3 resolutions and Spanish passed");
}
namespace {
static bool OpaqueMenuPixel(const ImDrawList& draw,ImVec2 point){
    const auto white_uv=ImGui::GetIO().Fonts->TexUvWhitePixel;
    auto side=[](ImVec2 a,ImVec2 b,ImVec2 p){return (b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x);};
    for(const auto& cmd:draw.CmdBuffer){
        if(cmd.UserCallback||point.x<cmd.ClipRect.x||point.y<cmd.ClipRect.y||
           point.x>=cmd.ClipRect.z||point.y>=cmd.ClipRect.w)continue;
        for(unsigned i=0;i+2<cmd.ElemCount;i+=3){
            const ImDrawVert* v[3]{};bool solid=true;
            for(unsigned n=0;n<3;++n){
                v[n]=&draw.VtxBuffer[cmd.VtxOffset+draw.IdxBuffer[cmd.IdxOffset+i+n]];
                solid&=v[n]->col==IM_COL32(0,0,0,255)&&v[n]->uv.x==white_uv.x&&v[n]->uv.y==white_uv.y;
            }
            if(!solid||side(v[0]->pos,v[1]->pos,v[2]->pos)==0)continue;
            const float a=side(v[0]->pos,v[1]->pos,point),b=side(v[1]->pos,v[2]->pos,point),c=side(v[2]->pos,v[0]->pos,point);
            if((a>=0&&b>=0&&c>=0)||(a<=0&&b<=0&&c<=0))return true;
        }
    }
    return false;
}
static unsigned OpaqueMenuCorners(const char* name){
    const auto* window=ImGui::FindWindowByName(name);CHECK(window&&window->Active);
    const auto rect=trial_graphics::ViewBounds(float(output.width),float(output.height),true);
    // Test rasterized pixel centres, including draw-command clipping. Checking
    // rectangle vertices alone misses ImGui's inset window-border clip.
    unsigned covered=0;
    for(const float x:{std::ceil(rect.x),std::floor(rect.x+rect.width)-1})
        for(const float y:{std::ceil(rect.y),std::floor(rect.y+rect.height)-1})
            covered+=OpaqueMenuPixel(*window->DrawList,{x+.5f,y+.5f});
    return covered;
}
static void CheckMenuEdgeCoverage(){
    const auto previous_output=output;const auto previous_border=ImGui::GetStyle().WindowBorderSize;
    Close();keyboard_mode=1;output={640,480};
    ImGui::GetStyle().WindowBorderSize=1;
    // Negative control: reproduce the previous borderless-looking window with
    // ImGui's default one-pixel border. All four opaque corners are clipped.
    ImGui::GetIO().DisplaySize={640,480};ImGui::NewFrame();const auto* view=ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(view->Pos);ImGui::SetNextWindowSize(view->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    ImGui::Begin("Legacy menu edge witness",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
        ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoNav);
    MenuCanvas(view).SettingsFrame(false);ImGui::End();ImGui::PopStyleVar();ImGui::Render();
    CHECK(OpaqueMenuCorners("Legacy menu edge witness")==0);

    ImGui::NewFrame();BeginMenu("Menu nested clip witness",ImGui::GetMainViewport());
    MenuCanvas clipped(ImGui::GetMainViewport());clipped.draw->PushClipRect({100,100},{200,200},true);
    clipped.Rect(0,0,640,480,IM_COL32(0,0,0,255));clipped.draw->PopClipRect();EndMenu();ImGui::Render();
    CHECK(ImGui::GetStyle().WindowBorderSize==1&&OpaqueMenuCorners("Menu nested clip witness")==0);
    const auto* nested=ImGui::FindWindowByName("Menu nested clip witness")->DrawList;
    CHECK(OpaqueMenuPixel(*nested,{150.5f,150.5f})&&!OpaqueMenuPixel(*nested,{99.5f,150.5f}));

    for(const auto size:{app::Mode{640,480},app::Mode{1280,800},app::Mode{1920,1080},
                        app::Mode{2560,1440},app::Mode{3440,1440},app::Mode{5120,1440}}){
        output=size;Close();
        for(unsigned kind:{1u,2u,3u,7u}){
            auto page=MakeList(kind);Publish(page);CHECK(OpaqueMenuCorners("Game menu rows")==4);
            const auto row=hits[1];Move((row.a.x+row.b.x)*.5f,(row.a.y+row.b.y)*.5f);Drain();
            CHECK(OpaqueMenuCorners("Game menu rows")==4);
            auto transition=page;transition.source.source_kind|=UC_HF_TRANSITION;
            TrialGraphicsMenuContext(0,0,0,0);TrialFrontendPublish(transition);DrawFrame();
            CHECK(frontend_presentation.transition&&OpaqueMenuCorners("Game menu rows")==4);
            CHECK(ImGui::GetStyle().WindowBorderSize==1);
        }
        auto options=MakeList(3);Publish(options);Click(0);
        CHECK(PanelOpen()&&OpaqueMenuCorners("Burner controls")==4);Drain();RightClick();EmptyAction();
        Click(options.source.count);CHECK(PanelOpen()&&OpaqueMenuCorners("Burner graphics")==4);
        ReadDraft();RightClick();EmptyAction();CHECK(ImGui::GetStyle().WindowBorderSize==1);
    }
    Close();TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);
    output=previous_output;ImGui::GetStyle().WindowBorderSize=previous_border;Settle();
    puts("PASS opaque menu corners: default-border failure reproduced; main, pause, options, failed mission, transitions, controls and graphics cover every canvas corner at 4:3, 16:10, 16:9 and ultrawide");
}
}
static void CheckDisplayAspectMenus(){
    const auto previous=output;trial_coop::Reset();trial_coop::SetAvailable(true);keyboard_mode=1;
    output={1920,1080};EnumerateModes();
    for(const auto size:{app::Mode{1280,800},app::Mode{1920,1200},app::Mode{2560,1600}})
        CHECK(std::count_if(modes.begin(),modes.end(),[&](auto mode){return mode.width==size.width&&mode.height==size.height;})==1);
    for(const auto size:{app::Mode{1280,800},app::Mode{1920,1200},app::Mode{2560,1600},app::Mode{3440,1440},app::Mode{5120,1440}}){
        output=size;Close();
        const float left=(std::max)(0.f,(size.width-size.height*(16.f/9.f))*.5f),right=size.width-left;
        if(size.width*10==size.height*16){
            const auto frame=trial_graphics::ViewBounds(float(size.width),float(size.height),true);
            CHECK(frame.x==0&&frame.y==0&&frame.width==size.width&&frame.height==size.height);
        }
        auto bounds=[&]{
            CHECK(!hits.empty());
            for(const auto& h:hits)CHECK(h.a.x>=left-1&&h.b.x<=right+1&&h.a.y>=0&&h.b.y<=size.height+1);
        };
        for(unsigned kind:{1u,2u,7u}){
            auto page=MakeList(kind);Publish(page);bounds();
            Click(0);const auto a=Take();CHECK(a.kind==UC_HF_ACTIVATE&&a.index==0);
        }
        auto main=MakeList(1);main.source.rows[0].callback=0x271730;
        std::strcpy(main.source.rows[0].label,"NewFrontend-Singleplayer-1");
        Publish(main);Click(1);CHECK(coop_open);bounds();CHECK(preview_records.size()==2);
        for(const auto& r:preview_records)CHECK(r.minimum.x>=left&&r.maximum.x<=right);
        Click(1);CHECK(coop_menu.choice[0]==1);RightClick();CHECK(!coop_open);EmptyAction();
        auto options=MakeList(3);Publish(options);bounds();
        Click(0);CHECK(PanelOpen()&&settings_page==1);bounds();
        const auto selected=Take();CHECK(selected.kind==UC_HF_SELECT&&selected.index==0);
        RightClick();CHECK(!PanelOpen());EmptyAction();
        Click(options.source.count);CHECK(PanelOpen());bounds();
        const float scale=(right-left)/640.f;
        const unsigned next_aspect[]={1,5,3,4,0,2};
        for(unsigned old=0;old<6;++old){
            draft.aspect=old;DrawFrame();ChangeSetting(2);CHECK(draft.aspect==next_aspect[old]);
            const auto aspect_row=GraphicsHit(2);
            ClickPoint(left+391*scale,(aspect_row.a.y+aspect_row.b.y)*.5f);
            CHECK(draft.aspect==old);
        }
        const auto slider=GraphicsHit(15);const float y=(slider.a.y+slider.b.y)*.5f;
        Move(left+418*scale,y);ImGui::GetIO().AddMouseButtonEvent(0,true);DrawFrame();
        CHECK(draft.fov==40);
        Move(left+480*scale,y);CHECK(draft.fov==65);
        Move(left+542*scale,y);CHECK(draft.fov==90);
        ImGui::GetIO().AddMouseButtonEvent(0,false);Settle();CHECK(draft.fov==90);
        ReadDraft();RightClick();CHECK(!PanelOpen());EmptyAction();
    }
    trial_coop::Reset();trial_coop::SetAvailable(false);output=previous;
    puts("PASS 16:10/ultrawide mouse menus: full 16:10 canvas, centered ultrawide safe area, six aspect choices, graphics, pause, failed mission and co-op previews");
}
static void CheckViewControls(){
    const auto saved_output=output;
    const auto saved_first=trial_controls::live_controls,saved_second=trial_controls::second_controls;
    const unsigned saved_applies=controls_applied;
    trial_coop::Reset();Close();
    trial_controls::live_controls=trial_controls::second_controls=trial_controls::Defaults();
    trial_controls::live_controls.keyboard[7][0]='Z';trial_controls::live_controls.keyboard[7][1]='Y';
    trial_controls::second_controls.controller[7][0]=23;
    trial_controls::second_controls.controller[7][1]=24;
    const auto expected_first=trial_controls::live_controls,expected_second=trial_controls::second_controls;
    auto page=[](bool paused=false){
        auto f=MakeList(3);f.list_kind=0;
        auto& s=f.source;s.kind=TRIAL_HF_CONTROLLER;s.count=1;s.selected=0;s.back_action=0x17;
        s.rows[0].row=s.owner;s.source_kind=paused?0x80000000u:0;
        return f;
    };
    auto shown=[](const char* text){return std::find(menu_text.begin(),menu_text.end(),trial_language::Ui(text))!=menu_text.end();};
    auto hit=[](const char* name){
        const auto found=std::find_if(hits.begin(),hits.end(),[&](const auto& h){return h.name==name;});
        CHECK(found!=hits.end());return *found;
    };
    auto change_device=[&](){
        const auto row=hit("setting");const auto bounds=trial_graphics::ViewBounds(float(output.width),float(output.height),true);
        ClickPoint(row.b.x-15*bounds.width/640.f,(row.a.y+row.b.y)*.5f);
    };
    auto back=[&](const TrialFrontendFrame& f){
        const auto a=Take();CHECK(a.kind==UC_HF_BACK&&a.epoch==f.source.epoch&&a.screen==f.source.screen&&
            a.owner==f.source.owner&&a.row==f.source.owner&&a.index==0);
    };
    auto description=[&](unsigned action,const char* group){
        CHECK(shown(ControlsName(action))&&shown(group));
        CHECK(std::any_of(menu_text.begin(),menu_text.end(),[&](const std::string& text){
            return text.size()>20&&std::string(trial_language::Ui(ControlsHelp(action))).rfind(text,0)==0;
        }));
    };
    for(const auto size:{app::Mode{640,480},app::Mode{1280,800},app::Mode{1920,1080},app::Mode{3440,1440}})
        for(unsigned language:{0u,4u}){
            output=size;trial_language::active=language;keyboard_mode=1;Move(0,0);
            auto f=page();Publish(f);
            CHECK(TrialGraphicsOpen()&&TrialFrontendOwns(f.source.owner,TRIAL_HF_CONTROLLER));
            CHECK(ImGui::FindWindowByName("View controls")->Active&&OpaqueMenuCorners("View controls")==4);
            CHECK(hits.size()==13&&shown("VIEW CONTROLS")&&shown("Keyboard and mouse"));
            CHECK(shown("Fire / attack")&&shown("Z")&&shown("Y")&&shown("Interact / dialogue skip"));
            CHECK(!shown("Mouse sensitivity")&&!shown("Left stick deadzone"));
            // A row is a description target, never a binding-capture request.
            const auto fire=hit("view control");ClickPoint((fire.a.x+fire.b.x)*.5f,(fire.a.y+fire.b.y)*.5f);
            CHECK(controls_capture_action<0&&!trial_controls::CaptureWaiting());EmptyAction();
            CHECK(std::any_of(menu_text.begin(),menu_text.end(),[&](const std::string& text){
                return std::string(trial_language::Ui(control_help[7])).rfind(text,0)==0&&!text.empty();
            }));
            // Real wheel and scrollbar input reach the entire reference list.
            GraphicsWheel(-1);CHECK(!shown("Fire / attack")&&shown("Guns wheel"));
            GraphicsWheel(-1);CHECK(shown("Guns wheel")&&shown("Melee / throwables wheel"));
            GraphicsWheel(2);CHECK(shown("Fire / attack"));
            const auto bar=hit("view controls scrollbar");
            ClickPoint((bar.a.x+bar.b.x)*.5f,bar.b.y-1);CHECK(shown("Toggle HUD"));
            ClickPoint((bar.a.x+bar.b.x)*.5f,bar.a.y+1);CHECK(shown("Fire / attack"));
            const size_t footer=hits.size()-3;
            Click(unsigned(footer+2));CHECK(!shown("Fire / attack"));
            Click(unsigned(footer));CHECK(shown("Fire / attack"));
            // Scrolling must move an off-screen selection into the visible rows,
            // including its group and help text, through all three mouse routes.
            const auto first=hit("view control");const float step=20.f*size.height/480.f;
            ClickPoint((first.a.x+first.b.x)*.5f,(first.a.y+first.b.y)*.5f+5*step);
            description(6,"COMBAT / INTERACTION");
            GraphicsWheel(-5);description(5,"COMBAT / INTERACTION");
            GraphicsWheel(5);description(34,"COMBAT / INTERACTION");
            ClickPoint((bar.a.x+bar.b.x)*.5f,bar.b.y-1);description(24,"TEAMMATE ORDERS");
            ClickPoint((bar.a.x+bar.b.x)*.5f,bar.a.y+1);description(34,"COMBAT / INTERACTION");
            ClickPoint((first.a.x+first.b.x)*.5f,(first.a.y+first.b.y)*.5f);
            for(unsigned i=0;i<17;++i)Click(unsigned(footer+2));
            description(18,"MOVEMENT / AIMING");
            ClickPoint((bar.a.x+bar.b.x)*.5f,bar.a.y+1);description(34,"COMBAT / INTERACTION");
            change_device();CHECK(shown("Controller - Player 1")&&controls_device==1&&controls_player==0);
            change_device();CHECK(shown("Controller - Player 2")&&controls_device==1&&controls_player==1);
            CHECK(shown(trial_controller::Label(23))&&shown(trial_controller::Label(24)));
            CHECK(shown("Down x2 / hold"));
            Click(unsigned(hits.size()-2));back(f);
            RightClick();back(f);Key(ImGuiKey_Escape);back(f);
            // Outgoing pixels remain visible, but cannot send Back to the next owner.
            auto sliding=f;sliding.source.source_kind|=UC_HF_TRANSITION;
            TrialFrontendPublish(sliding);DrawFrame();CHECK(!TrialGraphicsOpen());
            CHECK(ImGui::FindWindowByName("View controls")->Active&&OpaqueMenuCorners("View controls")==4);
            RightClick();EmptyAction();
            TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);DrawFrame();
            CHECK(!ImGui::FindWindowByName("View controls")->Active);RightClick();EmptyAction();
        }
    output={1920,1080};trial_language::active=0;
    // The owner opening pause owns the profile shown; mouse activity cannot switch it.
    for(bool pair:{false,true})for(unsigned player:{0u,1u}){
        CHECK(trial_coop::Request(trial_coop::Character::TZero,trial_coop::Character::TZero,pair));
        trial_coop::SetActive(true);trial_coop::ResetPauseOwner();
        trial_coop::pause_state.Sample(false,false);trial_coop::pause_state.Sample(player==0,player==1);
        trial_coop::pause_state.Consume(true);trial_coop::pause_state.Enter();
        CHECK(trial_coop::PauseOwner()==int(player));
        const bool pad=pair||player;
        auto f=page(true);Publish(f);CHECK(controls_player==player&&controls_device==pad);
        change_device();CHECK(controls_player==player&&controls_device==pad);
        CHECK(shown(player?"Controller - Player 2":pair?"Controller - Player 1":"Keyboard and mouse"));
        if(pad){
            Move(0,0);TrialFrontendPad(0,0,0,0,0);Settle();
            TrialFrontendPad(2,0,0,0,0);Settle();EmptyAction();
            TrialFrontendPad(0,0,0,0,0);Settle();
            TrialFrontendPad(0,0,255,0,0);Settle();back(f);
            TrialFrontendPad(0,0,0,0,0);Settle();
        }else{RightClick();back(f);}
        trial_coop::ResetPauseOwner();trial_coop::Reset();
    }
    // Held opening Back is ignored until release; a fresh Back remains usable.
    keyboard_mode=1;TrialFrontendPublish({});Settle();
    ImGui::GetIO().AddMouseButtonEvent(1,true);DrawFrame();
    auto f=page();TrialGraphicsMenuContext(0x800,f.source.screen,f.source.owner,0);
    TrialFrontendPublish(f);Settle();EmptyAction();
    ImGui::GetIO().AddMouseButtonEvent(1,false);Settle();EmptyAction();RightClick();back(f);
    CHECK(controls_applied==saved_applies&&!trial_controls::CaptureWaiting(0)&&!trial_controls::CaptureWaiting(1));
    CHECK(!std::memcmp(&trial_controls::live_controls,&expected_first,sizeof(expected_first)));
    CHECK(!std::memcmp(&trial_controls::second_controls,&expected_second,sizeof(expected_second)));
    trial_controls::live_controls=saved_first;trial_controls::second_controls=saved_second;
    controls_player=controls_device=0;keyboard_mode=1;trial_language::active=0;output=saved_output;
    TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);Settle();Drain();
    puts("PASS View Controls: current bindings, read-only rows, mouse wheel/drag/footer, original Back identity, held/transition guards, both pause owners, Spanish and four aspect ratios");
}
static void CheckSettingsHelpBounds(const char* window){
    const auto frame=trial_graphics::ViewBounds(float(output.width),float(output.height),true);
    const float sx=frame.width/640.f,sy=frame.height/480.f;
    std::vector<const TextBounds*> help;
    const unsigned limit=std::strcmp(window,"Burner graphics")==0?1:2;
    for(auto i=text_bounds.rbegin();i!=text_bounds.rend()&&help.size()<limit;++i)
        if(i->window==window&&i->anchor.y>=frame.y+330*sy&&i->anchor.y<frame.y+379*sy)help.push_back(&*i);
    CHECK(!help.empty());std::reverse(help.begin(),help.end());
    const float help_top=help.front()->anchor.y;
    float row_bottom=frame.y+73*sy,previous_bottom=0;unsigned lines=0;
    for(const auto& h:hits)if(h.a.y>=frame.y+73*sy&&h.b.y<help_top)
        row_bottom=std::max(row_bottom,h.b.y);
    for(const auto& t:text_bounds)if(t.window==window){
        if(t.anchor.y>=frame.y+73*sy&&t.anchor.y<help_top)row_bottom=std::max(row_bottom,t.maximum.y);
        if(std::find(help.begin(),help.end(),&t)==help.end())continue;
        // Inspect emitted foreground and shadow vertices, including the actual
        // original/HD font metrics and translated text's width fitting.
        CHECK(t.minimum.x>=frame.x+6*sx&&t.maximum.x<=frame.x+634*sx);
        CHECK(t.maximum.y<=frame.y+(379-8)*sy);
        CHECK(t.minimum.y>=row_bottom+8*sy);
        CHECK(!lines||t.minimum.y>=previous_bottom+2*sy);
        previous_bottom=t.maximum.y;++lines;
    }
    CHECK(lines>=1&&lines<=2);
}
static void CheckSettingsHelpLayout(){
    const auto saved_output=output;const auto saved_live=live;
    const unsigned saved_language=trial_language::active;
    const bool saved_textures=trial_graphics::textures_available;
    trial_coop::Reset();keyboard_mode=1;controls_player=0;
    for(const auto size:{app::Mode{640,480},app::Mode{1280,800},app::Mode{2560,1440},app::Mode{3440,1440},app::Mode{5120,1440}})
        for(unsigned language:{0u,4u})for(bool hd:{false,true}){
            Close();output=size;trial_language::active=language;live.hd_ui=hd;
            const auto frame=trial_graphics::ViewBounds(float(size.width),float(size.height),true);
            const float sx=frame.width/640.f,sy=frame.height/480.f;
            auto options=MakeList(3);Publish(options);Click(options.source.count);CHECK(PanelOpen());
            for(unsigned variant=0;variant<4;++variant){
                draft.fmv_scale=variant%3;draft.ragdolls=variant%3;draft_fog_mode=variant;
                trial_graphics::textures_available=variant!=3;
                for(unsigned row=0;row<23;++row){
                    Move(0,0);const auto hit=GraphicsHit(row);
                    Move(hit.a.x+3*sx,hit.a.y+3*sy);CheckSettingsHelpBounds("Burner graphics");
                }
            }
            Close();trial_graphics::textures_available=saved_textures;
            auto audio=MakeList(4);
            for(unsigned i=0;i<audio.source.count;++i)audio.source.rows[i].actions=UC_HF_ROW_LEFT|UC_HF_ROW_RIGHT;
            Publish(audio);message.clear();Settle();CheckSettingsHelpBounds("Original settings");
            for(const char* status:{"Changes applied and saved.","Could not save settings."}){
                message=status;Settle();CheckSettingsHelpBounds("Original settings");
            }
            Publish(options);Click(0);CHECK(PanelOpen()&&settings_page==1);
            for(unsigned device=0;device<2;++device){
                controls_device=device;ControlsReadDraft();Settle();
                for(unsigned row=0;row<ControlsCount();++row){
                    controls_scroll=std::min(row,ControlsCount()-8);Move(0,0);
                    Move(frame.x+350*sx,frame.y+(141+(row-controls_scroll)*20)*sy);
                    CheckSettingsHelpBounds("Burner controls");
                }
            }
            Close();
        }
    trial_graphics::textures_available=saved_textures;live=saved_live;output=saved_output;
    trial_language::active=saved_language;controls_device=controls_player=0;
    TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);Settle();Drain();
    puts("PASS settings help glyphs: Graphics, Audio and all Controls descriptions clear rows and frame border; English/Spanish, original/HD fonts, 4:3, 16:10, 16:9, 21:9 and 32:9");
}
static void CheckRollCall(){
    using Menu=RollCallMenu;
    using Prefs=RollCallOptions;
    namespace fs=std::filesystem;
    const auto game=fs::current_path();
    CHECK(!fs::exists(Prefs::path)); // Only run against a clean fixture.
    const auto temp=game/("test-roll-call-"+std::to_string(GetCurrentProcessId()));
    CHECK(fs::create_directory(temp));
    const auto count=roll_call::Installed().size();
    CHECK(count>0);
    std::vector<HitRecord> optionsRows;
    auto checkPauseLayout=[&](const char* backLabel){
        CHECK(OpaqueMenuCorners("Roll Call DLC")==4);
        CHECK(!hits.empty()&&hits.size()<=optionsRows.size());
        for(unsigned i=0;i<hits.size();++i){
            const auto& row=optionsRows[i];
            CHECK(hits[i].a.x==row.a.x&&hits[i].a.y==row.a.y&&hits[i].b.x==row.b.x&&hits[i].b.y==row.b.y);
        }
        CHECK(selections.size()==1);
        for(auto label:{"GAME PAUSED",rc_menu.level->label,"Select",backLabel})
            CHECK(std::find(menu_text.begin(),menu_text.end(),label)!=menu_text.end());
    };
    auto paused=[&](){
        CHECK(roll_call::active&&!roll_call::playing&&rc_menu.page==RollCallMenu::Paused);
        CHECK(roll_call::music::detail::command.load()&roll_call::music::detail::frozen);
        CHECK(hits.size()>=3&&hits.back().name=="pause");
        checkPauseLayout("Resume");
        for(auto label:{"Return to Game","Options","Exit to Main Menu"})
            CHECK(std::find(menu_text.begin(),menu_text.end(),label)!=menu_text.end());
    };
    auto noControlStrip=[](){
        for(const auto& text:text_bounds)
            CHECK(text.window!="Roll Call first person"||text.anchor.y<output.height*451.f/480.f);
    };
    for(auto size:{app::Mode{640,480},app::Mode{1920,1080}}){
        output=size;keyboard_mode=1;Move(0,0);
        trial_coop::SetAvailable(size.width>640);
        auto f=MakeList(1);
        f.source.rows[0].callback=0x271730;
        std::strcpy(f.source.rows[0].label,"NewFrontend-Singleplayer-1");
        Publish(f);
        CHECK(hits.size()==f.source.count+3+unsigned(size.width>640));
        Click(unsigned(hits.size())-2);
        CHECK(PanelOpen()&&settings_page==5&&hits.size()>=2);
        CHECK(std::any_of(menu_text.begin(),menu_text.end(),[](const auto& text){return text.starts_with("Early preview.");}));
        const unsigned editions=unsigned(hits.size())-1;
        unsigned tested=0;
        for(unsigned ed=0;ed<editions;++ed){
            Click(ed);CHECK(rc_menu.page==RollCallMenu::Title&&hits.size()==3);
            fs::current_path(temp);
            Click(2);CHECK(rc_menu.panel==Menu::Options&&hits.size()==6);
            optionsRows=hits;
            if(tested==0&&size.width==640){
                CHECK(fs::create_directory(Prefs::path));
                Click(0);Key(ImGuiKey_LeftArrow);Click(4);
                CHECK(rc_menu.panel==Menu::Audio&&!message.empty());
                Click(6);CHECK(rc_menu.panel==Menu::Options&&(roll_call::music::detail::volume.load()&255)==100);
                CHECK(fs::remove(Prefs::path));
                {std::ofstream bad{fs::path(Prefs::path)};bad<<"1\n0 0 0 260"; }
                CHECK(Prefs::Load().master==100);
                CHECK(fs::remove(Prefs::path));
                CHECK(!Prefs::Allowed(ImGuiKey_G));
                Prefs legacy;
                legacy.master=73;legacy.toggleAim=true;legacy.keys[Prefs::Use]=ImGuiKey_G;legacy.keys[Prefs::Reload]=ImGuiKey_E;
                CHECK(legacy.Save());
                const auto migrated=Prefs::Load();
                CHECK(migrated.master==73&&migrated.toggleAim&&migrated.keys[Prefs::Use]==ImGuiKey_R&&migrated.keys[Prefs::Reload]==ImGuiKey_E);
                CHECK(fs::remove(Prefs::path));
            }
            Click(0);CHECK(rc_menu.panel==Menu::Audio&&hits.size()==7);
            Key(ImGuiKey_LeftArrow);Settle();CHECK((roll_call::music::detail::volume.load()&255)==95);
            RightClick();CHECK(rc_menu.panel==Menu::Options&&(roll_call::music::detail::volume.load()&255)==100);
            Click(0);Key(ImGuiKey_LeftArrow);Click(4);
            CHECK(rc_menu.panel==Menu::Options&&Prefs::Load().master==95);
            Click(0);Click(5);Click(4);CHECK(Prefs::Load().master==100);
            Click(2);CHECK(rc_menu.panel==Menu::Controls&&hits.size()==8);
            Key(ImGuiKey_RightArrow);Click(3);Click(5);
            CHECK(Prefs::Load().mouse==105&&Prefs::Load().invertMouse);
            Click(2);Click(6);Click(5);CHECK(!Prefs::Load().invertMouse&&Prefs::Load().mouse==100);
            Click(3);CHECK(rc_menu.panel==Menu::Gameplay&&hits.size()==6);
            Click(2);Click(3);CHECK(Prefs::Load().toggleAim);
            Click(3);Click(4);Click(3);CHECK(!Prefs::Load().toggleAim);
            Click(4);CHECK(rc_menu.panel==Menu::Bindings&&hits.size()==Prefs::ActionCount+3);
            Click(Prefs::Use);Key(ImGuiKey_R);Settle();Click(Prefs::ActionCount);
            CHECK(Prefs::Load().keys[Prefs::Use]==ImGuiKey_R&&Prefs::Load().keys[Prefs::Reload]==ImGuiKey_E);
            Click(4);Click(Prefs::Use);Key(ImGuiKey_Escape);Settle();
            CHECK(rc_menu.panel==Menu::Bindings&&rc_menu.binding==-1);
            Click(Prefs::ActionCount+1);Click(Prefs::ActionCount);CHECK(Prefs::Load().keys[Prefs::Use]==ImGuiKey_E);
            Click(5);CHECK(rc_menu.page==Menu::Title&&rc_menu.panel==Menu::None);
            Key(ImGuiKey_O);Settle();CHECK(rc_menu.panel==Menu::Options);
            Key(ImGuiKey_Escape);Settle();CHECK(rc_menu.page==Menu::Title&&rc_menu.panel==Menu::None);
            fs::current_path(game);
            Click(0);CHECK(rc_menu.page==RollCallMenu::Levels);
            const unsigned first=rc_menu.may?0:2;
            const unsigned levels=unsigned(hits.size())-first-1;
            CHECK(levels>=1);
            if(!rc_menu.may){
                Click(1);CHECK(rc_menu.filter==1);
                Key(ImGuiKey_RightArrow);Settle();CHECK(rc_menu.filter==2);
                Click(1);CHECK(rc_menu.filter==0);
            }
            for(unsigned i=0;i<levels;i++){
                Click(first+i);CHECK(roll_call::active&&hits.empty());++tested;
                auto& map=*roll_call::active;
                auto& g=map.game;
                if(map.cine.active){
                    const float elapsed=map.cine.Seconds();
                    Key(ImGuiKey_Escape);Settle();paused();
                    CHECK(map.cine.active&&map.cine.Seconds()==elapsed);
                    Key(ImGuiKey_Escape);Settle();
                    CHECK(roll_call::playing&&map.cine.active&&map.cine.Seconds()>elapsed);
                    Key(ImGuiKey_Enter);Settle();
                    CHECK(!map.cine.active&&g.player.ammo==g.player.capacity);
                }
                for(int n=0;n<1800&&!g.events.ready;++n)g.events.Step(1.f/60,map.walker.feet);
                CHECK(g.events.ready&&g.player.ammo==g.player.capacity);
                keyboard_mode=0;DrawFrame();noControlStrip();
                keyboard_mode=1;DrawFrame();noControlStrip();
                if(rc_menu.atlas.size()==1024*1024*4&&
                   !std::memcmp(rc_menu.atlas.data()+rc_menu.atlas.size()-8,"RCHUD001",8)){
                    const float sx=size.width/640.f,sy=size.height/480.f;
                    auto corner=[](float u,float v,float x,float y,ImU32 tint){
                        for(const auto* draw:ImGui::GetDrawData()->CmdLists)for(const auto& vert:draw->VtxBuffer)
                            if(vert.uv.x==u/1024&&vert.uv.y==v/1024&&vert.col==tint&&
                               std::abs(vert.pos.x-x)<.1f&&std::abs(vert.pos.y-y)<.1f)return true;
                        return false;
                    };
                    const auto saved=live;
                    live.reticle_scale=100;live.reticle_colors[0]=0;
                    DrawFrame();
                    CHECK(corner(.5f,768.5f,48*sx,36*sy,IM_COL32_WHITE));
                    CHECK(corner(320.5f,799.5f,592*sx-32*sy,380*sy,IM_COL32_WHITE));
                    // A friendly firefighter can stand between the May spawn and
                    // the barricade. Check that prompt, then aim above the crew
                    // for the player's ordinary reticle color and size checks.
                    const float pitch=map.pitch;
                    const auto eye=map.walker.feet+roll_call::Vec{0,g.eyeHeight,0};
                    const int target=g.AimTarget(eye,{std::sin(map.yaw)*std::cos(pitch),std::sin(pitch),
                        std::cos(map.yaw)*std::cos(pitch)},map.faces);
                    if(target>=0&&!g.events.entities[target].hostile&&g.events.entities[target].kind=="Character"&&
                        !std::memcmp(rc_menu.atlas.data()+rc_menu.atlas.size()-16,"RCHUD002",8)){
                        CHECK(corner(768.5f,768.5f,320*sx-32*sy,208*sy,IM_COL32(26,255,26,255)));
                        map.pitch=1.15f;
                        DrawFrame();
                    }
                    CHECK(corner(704.5f,768.5f,320*sx-32*sy,208*sy,IM_COL32_WHITE));
                    live.reticle_scale=150;live.reticle_colors[0]=2;
                    DrawFrame();
                    CHECK(corner(704.5f,768.5f,320*sx-48*sy,192*sy,IM_COL32(255,64,64,255)));
                    map.pitch=pitch;
                    live=saved;
                    if(!std::memcmp(rc_menu.atlas.data()+rc_menu.atlas.size()-16,"RCHUD002",8)){
                        // Hold the simulation while checking both HUD slots, so the mission
                        // cannot advance or replace the test cards between input modes.
                        auto frame=[&](){map.waitRelease=true;DrawFrame();};
                        auto hasText=[](const char* s){return std::find(menu_text.begin(),menu_text.end(),s)!=menu_text.end();};
                        const bool wait=map.waitRelease;
                        auto original=g.events;
                        auto& ev=g.events;
                        ev.countdown=-1;ev.messageTime=8;ev.previousTime=2;
                        ev.messageIcon=rc_menu.may?1:2;ev.message="Current";
                        ev.previousIcon=rc_menu.may?3:7;ev.previousMessage=rc_menu.may?"PRESS CIRCLE TO USE":"Previous";
                        frame();
                        CHECK(corner(256.5f,896.5f,48*sx,57*sy,IM_COL32_WHITE));
                        CHECK(corner(512.5f,640.5f,48*sx+8*sy,60*sy,IM_COL32_WHITE));
                        CHECK(corner(768.5f,rc_menu.may?832.5f:512.5f,70*sx+8*sy,121*sy,IM_COL32_WHITE));
                        if(rc_menu.may){
                            CHECK(hasText("PRESS G TO USE"));
                            keyboard_mode=0;frame();
                            CHECK(hasText("PRESS BACK TO USE")&&ev.previousMessage=="PRESS CIRCLE TO USE");
                            keyboard_mode=1;
                            g.operating=250;g.operationTime=.10f;
                            frame();
                            CHECK(corner(512.5f,800.5f,320*sx-50*sy,282*sy,IM_COL32_WHITE));
                            CHECK(corner(603.5f,816.5f,320*sx,286*sy,IM_COL32_WHITE));
                            g.operating=-1;g.operationTime=0;
                        }
                        ev.previousTime=0;ev.messageIcon=6;ev.countdown=20;
                        frame();
                        CHECK(corner(768.5f,640.5f,48*sx+8*sy,85*sy,IM_COL32_WHITE));
                        CHECK(!hasText(rc_menu.may?"PRESS G TO USE":"Previous"));
                        ev.outcome=roll_call::Events::Outcome::Complete;
                        frame();
                        if(rc_menu.may)CHECK(corner(512.5f,832.5f,320*sx+186*sy,328*sy,IM_COL32_WHITE));
                        else CHECK(corner(512.5f,832.5f,320*sx-210*sy,170*sy,IM_COL32_WHITE)&&hasText("Enemies Killed"));
                        // An earlier import has the same base atlas but no portraits or statistics.
                        auto& version=rc_menu.atlas[rc_menu.atlas.size()-16];
                        version^=1;frame();version^=1;
                        CHECK(corner(.5f,960.5f,320*sx-256*sy,162*sy,IM_COL32_WHITE));
                        g.events=std::move(original);map.waitRelease=wait;
                        if(rc_menu.may||g.events.ThermalAvailable()){
                            auto savedEvents=g.events;
                            if(rc_menu.may){
                                Key(ImGuiKey_G);CHECK(!g.events.thermal);
                                CHECK(g.events.CrewAction(47,0)&&g.events.ThermalAvailable());
                            }
                            Key(ImGuiKey_G);CHECK(g.events.thermal);
                            if(!rc_menu.may){
                                g.events.Step(.5f,map.walker.feet);
                                DrawFrame();
                                CHECK(g.events.ThermalActive());
                                for(int x:{-1,1})for(int y:{-1,1})
                                    CHECK(corner(1023.5f,512.5f,320*sx+320*x*sy,240*(1-y)*sy,IM_COL32_WHITE));
                            }
                            keyboard_mode=0;roll_call::buttons=32;DrawFrame();DrawFrame();
                            CHECK(!g.events.thermal);
                            roll_call::buttons=0;DrawFrame();keyboard_mode=1;
                            g.events=std::move(savedEvents);
                        }
                    }
                }
                Key(ImGuiKey_C);CHECK(g.player.crouched&&g.eyeHeight<170);
                Key(ImGuiKey_C);CHECK(!g.player.crouched);
                auto& io=ImGui::GetIO();
                if(i==0){
                    Key(ImGuiKey_Escape);Settle();paused();
                    fs::current_path(temp);
                    Click(unsigned(hits.size())-2);Click(3);Click(2);Click(3);
                    Click(4);Click(Prefs::Crouch);Key(ImGuiKey_T);Settle();Click(Prefs::ActionCount);
                    Click(5);Click(0);
                    CHECK(roll_call::playing);
                    Key(ImGuiKey_C);CHECK(!g.player.crouched);
                    Key(ImGuiKey_T);CHECK(g.player.crouched);
                    Key(ImGuiKey_T);CHECK(!g.player.crouched);
                    io.AddMouseButtonEvent(1,true);DrawFrame();
                    io.AddMouseButtonEvent(1,false);DrawFrame();CHECK(g.player.aim);
                    Key(ImGuiKey_Escape);Settle();paused();
                    Click(unsigned(hits.size())-2);Click(3);Click(4);Click(3);
                    Click(4);Click(Prefs::ActionCount+1);Click(Prefs::ActionCount);
                    Click(5);Click(0);CHECK(!g.player.aim&&roll_call::playing);
                    fs::current_path(game);
                }
                io.AddMouseButtonEvent(1,true);DrawFrame();CHECK(g.player.aim&&roll_call::active);
                io.AddMouseButtonEvent(1,false);DrawFrame();CHECK(!g.player.aim);
                io.AddMouseButtonEvent(0,true);DrawFrame();
                io.AddMouseButtonEvent(0,false);DrawFrame();
                CHECK(g.player.ammo+1==g.player.capacity);
                Key(ImGuiKey_R);CHECK(g.player.reloading);
                auto pos=map.walker.feet;
                KeyEvent(ImGuiKey_Escape,true);Settle();paused();
                KeyEvent(ImGuiKey_Escape,false);Settle();
                KeyEvent(ImGuiKey_W,true);
                for(int frame=0;frame<180;++frame)DrawFrame();
                KeyEvent(ImGuiKey_W,false);DrawFrame();paused();
                CHECK(g.player.reloading&&g.player.ammo+1==g.player.capacity);
                CHECK(roll_call::Length(map.walker.feet-pos)==0);
                Click(unsigned(hits.size())-2);CHECK(rc_menu.panel==Menu::Options);
                Click(1);CHECK(rc_menu.panel==Menu::Graphics&&hits.size()==13);
                const auto previous=live;
                auto row=hits[8]; // Reticle is drawn before the weapon FOV slider.
                ClickPoint(row.b.x-40*(size.width/640.f),(row.a.y+row.b.y)*.5f);
                CHECK(reticle_page&&hits.size()==4);
                Click(3);CHECK(!reticle_page);
                draft.fov=live.fov==70?65:70;draft.weapon_fov=125;
                draft.scenery=false;draft.characters=true;
                Key(ImGuiKey_Escape);Settle();CHECK(confirm_back);
                Click(0);CHECK(rc_menu.panel==Menu::Options&&!confirm_back);
                Click(1);Click(12);CHECK(rc_menu.panel==Menu::Options);
                RightClick();paused();CHECK(roll_call::active.get()==&map&&roll_call::Length(map.walker.feet-pos)==0);
                Click(1);CHECK(rc_menu.confirmRestart&&hits.size()==2);
                checkPauseLayout("Cancel");
                Key(ImGuiKey_Escape);Settle();paused();
                Click(0);CHECK(roll_call::playing&&roll_call::active.get()==&map&&hits.empty());
                CHECK(map.fov==live.fov&&map.weaponFov==125&&!map.sceneryLights&&map.actorLights);
                live=previous;
                CHECK(!(roll_call::music::detail::command.load()&roll_call::music::detail::frozen));
                CHECK(g.player.reloading&&g.player.ammo+1==g.player.capacity);
                Key(ImGuiKey_W);Settle();
                CHECK(roll_call::Length(map.walker.feet-pos)>0);
                CHECK(roll_call::active);
                const float yaw=map.yaw;
                Key(ImGuiKey_RightArrow);CHECK(map.yaw>yaw);
                const auto before=map.start;
                Key(ImGuiKey_N);CHECK(map.start==(before+1)%map.starts.size());
                CHECK(roll_call::playing);
                const bool may=rc_menu.may;
                const unsigned checkpoint=map.start;
                Key(ImGuiKey_Escape);Settle();paused();
                if(hits.size()==5){
                    Click(1);Click(1);
                    CHECK(roll_call::playing&&map.start==checkpoint);
                    Key(ImGuiKey_Escape);Settle();paused();
                }
                Click(unsigned(hits.size())-3);Click(1);
                CHECK(roll_call::playing&&map.start==rc_menu.initialStart);
                Key(ImGuiKey_Escape);Settle();paused();
                Click(unsigned(hits.size())-1);
                CHECK(!roll_call::playing&&!roll_call::active&&rc_menu.page==RollCallMenu::Title);
                CHECK(rc_menu.may==may&&hits.size()==3&&hits[0].name=="start");
                const auto music=roll_call::music::detail::command.load();
                CHECK(!(music&(roll_call::music::detail::exploring|roll_call::music::detail::frozen)));
                CHECK(bool(music&roll_call::music::detail::track)==!may);EmptyAction();
                Click(0);CHECK(rc_menu.page==RollCallMenu::Levels&&hits.size()==levels+first+1);
            }
            auto pad=[](bool ok){
                keyboard_mode=0;
                TrialFrontendPad(0,0,0,0,0);Settle();
                TrialFrontendPad(0,ok?255:0,ok?0:255,0,0);DrawFrame();
                TrialFrontendPad(0,0,0,0,0);Settle();
            };
            pad(true);CHECK(roll_call::active);
            roll_call::buttons=16;Settle();paused();
            roll_call::buttons=0;Settle();pad(true);CHECK(roll_call::playing);
            pad(false);paused();
            TrialFrontendPad(1,0,0,0,0);DrawFrame();TrialFrontendPad(0,0,0,0,0);Settle();
            CHECK(rc_menu.pauseFocus==hits.size()-1);
            pad(true);CHECK(!roll_call::active&&rc_menu.page==RollCallMenu::Title);
            TrialFrontendPad(0x100,0,0,0,0);DrawFrame();TrialFrontendPad(0,0,0,0,0);Settle();
            CHECK(rc_menu.panel==Menu::Options);pad(true);CHECK(rc_menu.panel==Menu::Audio);
            pad(false);CHECK(rc_menu.panel==Menu::Options);pad(false);CHECK(rc_menu.panel==Menu::None);
            pad(true);CHECK(rc_menu.page==RollCallMenu::Levels);
            Click(unsigned(hits.size())-1);CHECK(rc_menu.page==RollCallMenu::Title);
            Key(ImGuiKey_Enter);Settle();CHECK(rc_menu.page==RollCallMenu::Levels);
            RightClick();CHECK(rc_menu.page==RollCallMenu::Title);
            Click(1);CHECK(rc_menu.page==RollCallMenu::Editions);
        }
        CHECK(tested==count);
        Key(ImGuiKey_Escape);Settle();CHECK(!PanelOpen());EmptyAction();
    }
    CHECK(fs::remove(temp/Prefs::path)&&fs::remove(temp));
    std::puts("PASS pause and restart match Options rows and frame, no gameplay control strip on keyboard or controller");
    std::puts("PASS prototype options, audio preview, save failure and recovery, controls, gameplay, key swaps, in-game rebind, graphics, reticle and pause continuity");
    std::puts("PASS native Roll Call menu, all installed maps, crouching, aiming, firing, reloading, pause, resume, restart, title exit, mouse, keyboard and controller transitions");
}

int main(int argc,char** argv){
    ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.LogFilename=nullptr;
    trial_coop::Reset();trial_coop::SetAvailable(false);
    CHECK(SetEnvironmentVariableW(L"UCRR_COOP_TEST",nullptr));
    TrialGraphicsFonts(/* GAME_PATH */);
    // Match the backend's first texture upload: adding any font after the
    // retail atlas rewrite silently rebuilds it and loses the custom glyphs.
    unsigned char* atlas_pixels=nullptr;int atlas_width=0,atlas_height=0;
    io.Fonts->GetTexDataAsRGBA32(&atlas_pixels,&atlas_width,&atlas_height);
    CHECK(atlas_pixels&&atlas_width>0&&atlas_height>0);
    // Original font and co-op atlas rewrites must retain the Guide pictures.
    CHECK(rexglue_guide::ui::pictures_ready);
    for(unsigned i=0;i<9;++i){
        const auto* rect=io.Fonts->GetCustomRectByIndex(rexglue_guide::ui::picture_rects[i]);
        CHECK(rect->IsPacked()&&rect->Width==64&&rect->Height==64);
        for(unsigned y=0;y<64;++y)
            CHECK(!std::memcmp(atlas_pixels+(size_t(rect->Y+y)*atlas_width+rect->X)*4,
                gamerpics[i]+y*256,256));
    }
    for(auto* font:{body_font,title_font,TrialFrontendFontForUi(body_font),TrialFrontendFontForUi(title_font)}){
        CHECK(font);
        for(const char* c="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";*c;++c){
            const auto* glyph=font->FindGlyphNoFallback(ImWchar(*c));
            CHECK(glyph&&glyph->Codepoint==unsigned(*c)&&glyph->U1>glyph->U0);
        }
    }
    CHECK(rexglue_guide::ui::Regular()->FindGlyphNoFallback('A'));
    CHECK(trial_coop::Available()&&!trial_coop::Requested()&&!trial_coop::Active());
    CHECK(preview_initializations==1&&preview_finalizations==1);
    CHECK(body_font&&title_font&&std::strstr(body_font->GetDebugName(),"Urban Chaos"));
    float back_uv[4]{};CHECK(TrialMenuIconUV(VK_RBUTTON,back_uv));
    io.Fonts->SetTexID(ImTextureID(1));
    if(argc==2&&!std::strcmp(argv[1],"--roll-call")){
        CheckRollCall();ImGui::DestroyContext();return 0;
    }
    CheckLegacyFogSettings();CHECK(applied==8);
    const unsigned before_ui=applied;
    CheckSize(640,480);CheckSize(1280,800);CheckSize(1920,1080);CheckSize(2560,1440);CheckSize(2560,1600);
    CheckNativeConfirmTransitions();
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}}){
        output=size;auto f=MakeList(2);f.list_kind=0;f.source.kind=UC_HF_OBJECTIVES;f.source.count=1;
        f.source.back_action=0x17;f.source.rows[0].row=f.source.owner;
        Publish(f);CheckStrip(3);
        UcHybridFrontendAction no_action{};
        TrialFrontendObjectivesInput(true);CHECK(!TrialFrontendTakeAction(no_action)); // Held opener cannot close the new screen.
        TrialFrontendObjectivesInput(false);TrialFrontendObjectivesInput(true);
        CHECK(Take().kind==UC_HF_BACK);
        TrialFrontendObjectivesInput(true);CHECK(!TrialFrontendTakeAction(no_action)); // No auto-repeat.
        TrialFrontendObjectivesInput(false);
        for(unsigned i=0;i<3;++i){Click(i);const auto a=Take();CHECK(a.kind==(i==0?UC_HF_LEFT:i==1?UC_HF_BACK:UC_HF_RIGHT));}
        Key(ImGuiKey_UpArrow);CHECK(Take().kind==UC_HF_LEFT);
        Key(ImGuiKey_DownArrow);CHECK(Take().kind==UC_HF_RIGHT);
        ImGui::GetIO().AddMouseWheelEvent(0,-1);DrawFrame();CHECK(Take().kind==UC_HF_RIGHT);Settle();
        RightClick();CHECK(Take().kind==UC_HF_BACK);
        keyboard_mode=0;Publish(f);CHECK(hits.empty());keyboard_mode=1;
    }
    for(unsigned count:{3u,4u}){
        auto f=MakeList(1);f.list_kind=0;f.source.kind=UC_HF_DIALOG;f.source.count=count;
        std::strcpy(f.source.title,"NewFrontEnd-EMH-1");
        const char* keys[]={"NewFrontEnd-EMH-2","NewFrontEnd-EMH-3","NewFrontEnd-EMH-4","NewFrontEnd-EMH-5"};
        for(unsigned i=0;i<count;++i){std::strcpy(f.source.rows[i].label,keys[i]);f.source.rows[i].callback=0x280000+16*i;}
        CHECK(TrialFrontendSupported(f));Publish(f);CheckStrip(count);
        CHECK(hits[1].a.y>hits[0].a.y);
        for(unsigned i=0;i<count;++i){Click(i);auto a=Take();CHECK(a.kind==UC_HF_ACTIVATE&&a.index==i);}
        RightClick();auto a=Take();CHECK(a.kind==UC_HF_BACK);
        CheckVisualHandoff(f);
        keyboard_mode=0;Publish(f);CHECK(hits.empty()&&!frontend_presentation.visible);
        keyboard_mode=1;f.source.rows[0].callback=0;CHECK(!TrialFrontendSupported(f));
    }

    for(unsigned kind:{4u,5u,6u}){
        auto page=MakeList(kind);
        for(unsigned i=0;i<page.source.count;++i){page.source.rows[i].actions=UC_HF_ROW_LEFT|UC_HF_ROW_RIGHT;std::strcpy(page.values[i],"16");}
        keyboard_mode=1;Publish(page);CHECK(hits.size()==page.source.count+(kind==4?2:1));
        auto r=hits[0];ClickPoint(r.a.x+345*output.width/640.f,(r.a.y+r.b.y)/2);
        auto action=Take();CHECK(action.kind==UC_HF_LEFT&&action.index==0);
        Key(ImGuiKey_RightArrow);action=Take();CHECK(action.kind==UC_HF_RIGHT&&action.index==0);
        RightClick();action=Take();CHECK(action.kind==UC_HF_BACK);
        auto transition=page;transition.source.source_kind|=UC_HF_TRANSITION;
        TrialFrontendPublish(transition);DrawFrame();CHECK(!TrialFrontendOwns(page.source.owner,UC_HF_LIST));
        Key(ImGuiKey_RightArrow);EmptyAction();
        keyboard_mode=0;Publish(page);
        if(kind==4){
            CHECK(hits.size()==page.source.count+2&&TrialGraphicsOpen());
            trial_audio::output_channels=8;TrialSoundOutput=0;trial_audio::Initialize();
            for(unsigned m=1;m<=3;++m){
                auto row=hits[page.source.count];
                ClickPoint(row.b.x-10*output.width/640.f,(row.a.y+row.b.y)/2);
                CHECK(trial_audio::requested==m%3&&TrialSoundOutput==m%3&&trial_audio::Active()==m%3);EmptyAction();
            }
            TrialFrontendPad(0,0,0,0,0);Settle();TrialFrontendPad(8,0,0,0,0);Settle();
            CHECK(trial_audio::requested==1&&trial_audio::Active()==1);EmptyAction();
            TrialFrontendPad(0,0,0,0,0);Settle();TrialFrontendPad(0,0,255,0,0);Settle();
            action=Take();CHECK(action.kind==UC_HF_BACK);
            TrialFrontendPad(0,0,0,0,0);Settle();
            CHECK(app::audio_saves==4);trial_audio::output_channels=2;
        }else CHECK(hits.empty()&&!TrialGraphicsOpen());
        keyboard_mode=1;
    }
    std::printf("UI totals: input changes=%u, applies=%u, frames=%u\n",input_changes,applied-before_ui,frames);
    CHECK(input_changes>10&&applied==before_ui+5*26&&frames>100);
    CheckHealthOptions();
    CheckPerPlayerSettings();
    CheckOwnedPauseNavigation();
    CheckCheats();
    TrialFrontendPublish({});TrialGraphicsMenuContext(0,0,0,0);DrawFrame();
    movie_progress=.5f;DrawFrame();
    CHECK(ImGui::FindWindowByName("Hold to skip movie")->Active);
    movie_progress=0;DrawFrame();CHECK(!ImGui::FindWindowByName("Hold to skip movie")->Active);
    CheckHealthPackHud();
    CheckHealthBindingSymbols();
    CheckReviveCountdown();
    CheckRevivePrompts();
    CheckCoopDivider();
    CheckMainOrder();
    CheckOnlineHub();
    CheckMultiplayerHubs();
    CheckMultiplayerSetup();
    CheckMenuDeviceHandoff();
    CheckCoopSelector();
    CheckCoopCampaignHeader();
    CheckDisplayAspectMenus();
    CheckMenuEdgeCoverage();
    CheckViewControls();
    CheckSettingsHelpLayout();
    trial_language::active=4;
    CHECK(std::strcmp(trial_language::Ui("Controls"),"Controles")==0);
    CHECK(std::strcmp(trial_language::Ui("Movement inertia"),"Inercia de movimiento")==0);
    CHECK(std::strcmp(trial_language::Ui("Controller + mouse"),"Mando + rat\xc3\xb3n")==0);
    CHECK(std::strcmp(trial_language::Ui("Use controller and mouse together in single-player gameplay. Menus use the last active device."),
        "Usa mando y rat\xc3\xb3n a la vez en partidas de un jugador. Los men\xc3\xbas usan el \xc3\xbaltimo dispositivo activo.")==0);
    CHECK(std::strcmp(trial_language::Ui("Keep the original movement build-up. Off makes movement input respond immediately."),
        "Conserva la aceleraci\xc3\xb3n gradual original. Desactivada, el movimiento responde de inmediato.")==0);
    CHECK(std::strcmp(trial_language::Ui("Next Firearm"),"Siguiente arma de fuego")==0);
    CHECK(std::strcmp(trial_language::Ui("Previous Firearm"),"Arma de fuego anterior")==0);
    CHECK(std::strcmp(trial_language::Ui("Equip or select the next available firearm."),"Equipa o selecciona la siguiente arma de fuego disponible.")==0);
    CHECK(std::strcmp(trial_language::Ui("Equip or select the previous available firearm."),"Equipa o selecciona el arma de fuego anterior disponible.")==0);
    CHECK(std::strcmp(trial_language::Ui("FMV scaling"),"Escala de v\xc3\xad" "deos")==0);
    CHECK(std::strcmp(trial_language::Ui("Fill"),"Llenar")==0);
    CHECK(std::strcmp(trial_language::Ui("Death convulsions"),"Convulsiones al morir")==0);
    CHECK(std::strcmp(trial_language::Ui("Gameplay blur"),"Desenfoque en el juego")==0);
    CHECK(std::strcmp(trial_language::Ui("Scene softening when aiming or downed. Shared by both co-op views."),
        "Suaviza la escena al apuntar o quedar abatido. Afecta a ambas vistas cooperativas.")==0);
    CHECK(std::strcmp(trial_language::Ui("Frame ghosting"),"Estelas de imagen")==0);
    CHECK(std::strcmp(trial_language::Ui("Iron sights"),"Miras de hierro")==0);
    CHECK(std::strcmp(trial_language::Ui("Previous-frame trails in gameplay and cutscenes. Shared by both co-op views."),
        "Estelas del fotograma anterior en partidas y cinem\xc3\xa1ticas. Afecta a ambas vistas cooperativas.")==0);
    CHECK(std::strcmp(trial_language::Ui("Original aspect ratio"),"Proporciones originales")==0);
    CHECK(std::strcmp(trial_language::Ui("Fill stretch"),"Llenar estirando")==0);
    CHECK(std::strcmp(trial_language::Ui("Nick Mason"),"Nick Mason")==0);
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}}){
        output=size;auto page=MakeList(3);Publish(page);
        Click(page.source.count);CHECK(PanelOpen());
        CheckGraphicsHits();
        for(const auto& hit:hits)CHECK(hit.a.x>=0&&hit.b.x<=float(output.width)+1);
        RightClick();CHECK(!PanelOpen());EmptyAction();
    }
    for(const auto size:{app::Mode{640,480},app::Mode{1920,1080},app::Mode{2560,1440}})
        for(unsigned language:{0u,4u})for(unsigned player:{0u,1u}){
            output=size;trial_language::active=language;auto page=MakeList(3);Publish(page);
            Click(page.source.count);CHECK(PanelOpen());settings_player=player;ReadDraft();Settle();
            const auto before=trial_graphics::Snapshot(player),other=trial_graphics::Snapshot(1-player);
            ChangeSetting(17);CHECK(reticle_page&&hits.size()==6);
            for(const auto& hit:hits)CHECK(hit.a.x>=0&&hit.b.x<=float(output.width)+1&&hit.a.y>=0&&hit.b.y<=float(output.height));
            for(unsigned i=0;i<4;++i){
                const auto old=draft.reticle_colors[i];ChangeSetting(i+1);
                CHECK(draft.reticle_colors[i]==(old+1)%std::size(trial_graphics::ReticlePalette));
            }
            CHECK(Dirty()&&trial_graphics::Snapshot(player).reticle_colors==before.reticle_colors);
            RightClick();CHECK(PanelOpen()&&!reticle_page);CheckGraphicsHits();
            CHECK(Apply()&&!Dirty()&&trial_graphics::Snapshot(1-player).reticle_colors==other.reticle_colors);
            ChangeSetting(17);CHECK(reticle_page);ChangeSetting(1);ReadDraft();CHECK(!Dirty());
            Click(5);CHECK(!reticle_page&&PanelOpen());RightClick();CHECK(!PanelOpen());EmptyAction();
        }
    trial_language::active=0;
    CHECK(std::strcmp(trial_language::Ui("Controls"),"Controls")==0);
    ImGui::DestroyContext();std::puts("PASS actual menu UI + original fonts offline; no live scene or visual parity claim");
}
