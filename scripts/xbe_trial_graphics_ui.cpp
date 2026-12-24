#include "xbe_player_actions.h"
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>
#include "imgui.h"
#include "xbe_weapon_wheel_ui.h"
#include "xbe_graphics_settings.h"
#include "xbe_audio_output.h"
#include "xbe_trial_graphics_ui.h"
#include "xbe_frontend.h"
#include "xbe_intro_skip.h"
#include "xbe_frontend_fonts.h"
#include "xbe_pc_prompts.h"
#include "xbe_controls.h"
#include "xbe_language.h"
#include "xbe_spanish_ui.h"
#include "xbe_controls_capture.h"
#include "xbe_coop_menu.h"
#include "xbe_coop_preview.h"
#include "xbe_coop_cinematics.h"
#include "xbe_coop_interactions.h"
#include "xbe_coop_death.h"
#include "xbe_coop_pause.h"
#include "xbe_health_packs.h"
#include "xbe_health_settings.h"
#include "xbe_host_input.h"
#include "xbe_cheats.h"
#include "xbe_roll_call.h"
#include "xbe_roll_call_audio.h"
uint64_t TrialRollCallMenuTexture(const uint8_t*,size_t,uint64_t);
#include "xbe_xrevive_popups_ui.inc"
#include "xbe_online_guide_ui.inc"

bool TrialSmoothFog = false;
bool TrialDistanceFog = true;
uint32_t TrialFogDistanceMode = 0;

namespace {
struct Menu { uint32_t manager=0, screen=0, owner=0, kind=0; };
std::mutex context_lock;
Menu context, opened;
unsigned profile_live[7]{},profile_draft[7]{},profile_expected[7]{},profile_pending[7]{};
bool profile_valid=false,profile_apply=false;
Menu profile_origin;
Menu quit_origin;
uint64_t quit_epoch=0;
std::atomic<bool> quit_open=false;
std::atomic<bool> coop_open=false;
trial_coop::MenuState coop_menu;
unsigned coop_preview_choice[2]{trial_coop::CharacterCount,trial_coop::CharacterCount};
double coop_preview_started[2]{};
trial_coop::MenuPad coop_pad[2];
std::atomic<unsigned> coop_pad_events=0;
bool quit_submitted=false;
unsigned quit_selection=1;
TrialFrontendFrame frontend;
TrialFrontendPresentation frontend_presentation;
UcHybridFrontendAction frontend_action{};
TrialFrontendNameActionData frontend_name_action{};
std::atomic<bool> frontend_active=false;
std::atomic<bool> frontend_directional=false;
std::atomic<unsigned> frontend_events=0;
std::atomic<uint64_t> navigation_generation=1;
// ImGui may spread rapid taps over several frames. Confirm belongs to the
// native page that received its window event, never a later page's key queue.
std::atomic<uint64_t> native_confirm_generation=0;
std::atomic<bool> frontend_text_entry=false,frontend_transition=false;
bool TakeNativeConfirm(bool ready){
    const auto received=native_confirm_generation.exchange(0);
    return ready&&received&&received==navigation_generation.load();
}
std::atomic<bool> panel_open=false, open_requested=false;
std::atomic<unsigned> settings_page=0; // 0 Graphics, 1 Controls, 2 Language, 3 Cheats, 4 Gameplay, 5 Roll Call.
unsigned settings_player=0;
int settings_pause_player=-1;
uint64_t cheats_epoch=0;
void ControlsReadDraft();
void ControlsOpen(int player);
void LanguageReadDraft();
void ControlsCancelCapture();
trial_graphics::Draft draft;
bool draft_fps=true, confirm_back=false;
bool reticle_page=false;
unsigned reticle_focus=0;
uint32_t draft_fog_mode=1;
std::string message;
ImFont *body_font=nullptr, *title_font=nullptr;
std::vector<app::Mode> modes;

bool SameMenu(const Menu& a,const Menu& b) {
    return a.kind && a.manager==b.manager && a.screen==b.screen && a.owner==b.owner && a.kind==b.kind;
}
bool PanelOpen(){return panel_open.load()||open_requested.load();}
uint32_t FogMode(){
    return !TrialDistanceFog?0:TrialFogDistanceMode==1?3:TrialSmoothFog?2:1;
}
void ReadDraft() {
    draft=trial_graphics::Snapshot(settings_player);draft_fps=TrialShowFps;draft_fog_mode=FogMode();
}
bool Dirty() {
    auto live=trial_graphics::Snapshot(settings_player);const auto&a=draft.settings;const auto&b=live.settings;
    return a.width!=b.width||a.height!=b.height||a.display_mode!=b.display_mode||
        a.render_percent!=b.render_percent||a.vsync!=b.vsync||a.fps_cap!=b.fps_cap||a.aniso!=b.aniso||
        draft.fov!=live.fov||draft.weapon_fov!=live.weapon_fov||draft.fmv_scale!=live.fmv_scale||draft.aspect!=live.aspect||draft.msaa!=live.msaa||draft.scenery!=live.scenery||
        draft.characters!=live.characters||draft.character_quality!=live.character_quality||draft.death_convulsions!=live.death_convulsions||draft.gameplay_blur!=live.gameplay_blur||draft.frame_ghosting!=live.frame_ghosting||draft.first_person_body!=live.first_person_body||draft.iron_sights!=live.iron_sights||
        draft.world_textures!=live.world_textures||draft.ragdolls!=live.ragdolls||draft.hd_ui!=live.hd_ui||draft.reticle_scale!=live.reticle_scale||draft.reticle_colors!=live.reticle_colors||draft_fps!=TrialShowFps||draft_fog_mode!=FogMode();
}
struct RollCallMenu {
    enum Page { Editions, Title, Levels, Paused } page=Editions;
    enum Panel { None, Options, Audio, Graphics, Controls, Gameplay, Bindings } panel=None;
    unsigned optionFocus=0,settingFocus=0;
    int binding=-1;
    bool aimHeld=false,aimLatched=false,thermalHeld=false;
    bool may=false, startHeld=false, confirmRestart=false;
    unsigned edition=0, focus=0, filter=0, pauseFocus=0, confirmFocus=0, initialStart=0;
    const roll_call::Entry* level=nullptr; // Stable entry in Installed().
    std::vector<uint8_t> atlas;
    void Reset(){
        roll_call::playing=false;
        roll_call::active.reset();
        if(page!=Editions)roll_call::music::End();
        *this=RollCallMenu{};
    }
    bool Load(bool is_may){
        try{
            std::filesystem::path dir=is_may?"roll-call/may":"roll-call/october";
            auto image=dir/"menu.rcui";
            auto track=is_may?std::filesystem::path{}:dir/"menu.wav";
            if(!roll_call::Regular(image)||(!is_may&&!roll_call::Regular(track)))return false;
            std::ifstream in(image,std::ios::binary|std::ios::ate);
            if(in.tellg()!=std::streamoff(1024*1024*4))return false;
            std::vector<uint8_t> data(1024*1024*4);
            in.seekg(0);
            if(!in.read(reinterpret_cast<char*>(data.data()),data.size())||
               !roll_call::music::LoadSounds(dir/"sounds.rcpcm")||!roll_call::music::Begin(track))return false;
            atlas=std::move(data);
            may=is_may;page=Title;filter=focus=0;
            return true;
        }catch(const std::exception&){return false;}
    }
} rc_menu;
void RollCallPanel(RollCallMenu::Panel panel){
    rc_menu.panel=panel;
    rc_menu.binding=-1;
    rc_menu.settingFocus=0;
    message.clear();frontend_events=0;++navigation_generation;
}
void Close() {
    rc_menu.Reset();
    ControlsCancelCapture();
    reticle_page=false;
    panel_open=false;open_requested=false;confirm_back=false;message.clear();
    frontend_events=0;++navigation_generation;TrialGraphicsInputChanged();
}
bool Apply() {
    bool old_fps=TrialShowFps,old_fog=TrialSmoothFog,old_distance_fog=TrialDistanceFog;
    const uint32_t old_distance_mode=TrialFogDistanceMode;
    TrialShowFps=draft_fps;
    // Keep the three existing config keys compatible. Inactive legacy flags
    // survive an unrelated Apply; selecting a different mode sets them together.
    if(draft_fog_mode!=FogMode()){
        TrialDistanceFog=draft_fog_mode!=0;
        TrialFogDistanceMode=draft_fog_mode==3?1:0;
        TrialSmoothFog=draft_fog_mode==2;
    }
    if(!trial_graphics::Apply(draft,message,settings_player)){
        TrialShowFps=old_fps;TrialSmoothFog=old_fog;TrialDistanceFog=old_distance_fog;
        TrialFogDistanceMode=old_distance_mode;return false;
    }
    ReadDraft();return true;
}
void EnumerateModes() {
    modes={{0,0}};
    auto add=[](app::Mode m){
        if(m.width<640||m.height<480)return;
        for(const auto& existing:modes)if(existing.width==m.width&&existing.height==m.height)return;
        modes.push_back(m);
    };
    // Windowed/borderless output sizes are useful even without an exclusive monitor mode.
    for(auto mode:{app::Mode{1280,720},{1280,800},{1600,900},{1920,1080},{1920,1200},{2560,1080},{2560,1440},{2560,1600},{3440,1440},{3840,1600},{3840,2160},{5120,1440}})add(mode);
    MONITORINFOEXW monitor{};monitor.cbSize=sizeof(monitor);
    if(GetMonitorInfoW(MonitorFromWindow(static_cast<HWND>(app::Window()),MONITOR_DEFAULTTOPRIMARY),&monitor)) {
        DEVMODEW mode{};mode.dmSize=sizeof(mode);
        for(DWORD i=0;EnumDisplaySettingsW(monitor.szDevice,i,&mode);++i)add({mode.dmPelsWidth,mode.dmPelsHeight});
    }
    add(app::Output());
    std::sort(modes.begin()+1,modes.end(),[](auto a,auto b){return a.width!=b.width?a.width<b.width:a.height<b.height;});
}
constexpr ImU32 white=IM_COL32(239,241,239,255),muted=IM_COL32(139,144,141,255);
constexpr ImU32 disabled=IM_COL32(80,84,81,255),frame_color=IM_COL32(118,126,121,255);

// Match the original 640x480 menu bands. Text keeps its proportions as the
// framed panel expands to widescreen; input uses exactly the drawn rectangles.
struct MenuCanvas {
    ImDrawList* draw;
    float sx,sy;ImVec2 origin;
    explicit MenuCanvas(const ImGuiViewport* v,bool menu=true):draw(ImGui::GetWindowDrawList()){
        const auto r=trial_graphics::ViewBounds(v->Size.x,v->Size.y,menu);
        sx=r.width/640.f;sy=r.height/480.f;origin={v->Pos.x+r.x,v->Pos.y+r.y};
    }
    ImVec2 Point(float x,float y)const{return {origin.x+x*sx,origin.y+y*sy};}
    ImFont* Font(bool title=false)const{return TrialFrontendFontForUi(title&&title_font?title_font:body_font?body_font:ImGui::GetFont());}
    float Width(const char* text,float height,bool title=false)const{
        text=trial_language::Ui(text);
        return Font(title)->CalcTextSizeA(height*sy,100000,0,text).x/sx;
    }
    void Rect(float x,float y,float w,float h,ImU32 color){draw->AddRectFilled(Point(x,y),Point(x+w,y+h),color);}
    void Line(float x,float y,float w,ImU32 color=frame_color){draw->AddLine(Point(x,y),Point(x+w,y),color,std::max(1.f,sy));}
    void Text(const char* text,float x,float y,float height,ImU32 color=white,float max_width=0,bool title=false,bool translate=true){
        if(translate)text=trial_language::Ui(text);
        if(max_width>0)height*=std::min(1.f,max_width/std::max(1.f,Font(title)->CalcTextSizeA(height*sy,100000,0,text).x/sx));
        const auto p=Point(x,y);const float px=height*sy;
        draw->AddText(Font(title),px,{p.x+sy,p.y+sy},IM_COL32(0,0,0,(210*(color>>IM_COL32_A_SHIFT)+127)/255),text);
        draw->AddText(Font(title),px,p,color,text);
    }
    void Center(const char* text,float x,float y,float width,float height,ImU32 color=white,bool title=false){
        height*=std::min(1.f,width/std::max(1.f,Width(text,height,title)));
        Text(text,x+(width-Width(text,height,title))*.5f,y,height,color,0,title);
    }
    void Selection(float x,float y,float width,float height){
        // A faint, fading selection bar, never a boxed desktop button.
        const ImU32 lit=IM_COL32(159,173,162,57),clear=IM_COL32(159,173,162,0);
        draw->AddRectFilledMultiColor(Point(x,y),Point(x+width,y+height),lit,clear,clear,lit);
        draw->AddRectFilledMultiColor(Point(x,y),Point(x+width,y+1),IM_COL32(187,199,189,88),clear,clear,IM_COL32(187,199,189,88));
    }
    bool Hit(const char* id,float x,float y,float width,float height){
        ImGui::SetCursorScreenPos(Point(x,y));
        return ImGui::InvisibleButton(id,{width*sx,height*sy});
    }
    void Arrow(float x,float y,bool right,ImU32 color){
        const float direction=right?1.f:-1.f;
        draw->AddTriangleFilled(Point(x+direction*3.5f,y),Point(x-direction*3.5f,y-5),Point(x-direction*3.5f,y+5),color);
    }
    bool Icon(unsigned code,float x,float y,float size,ImU32 color=IM_COL32_WHITE){
        float uv[4];
        if(!TrialMenuIconUV(code,uv))return false;
        draw->AddImage(ImGui::GetIO().Fonts->TexID,Point(x,y),Point(x+size*sy/sx,y+size),{uv[0],uv[1]},{uv[2],uv[3]},color);
        return true;
    }
    void Footer(float top=382){
        Rect(0,top,640,480-top,IM_COL32(0,0,0,255));Line(0,top,640);
    }
    void SettingsFrame(bool paused,const char* title="GRAPHICS",bool shade=true,bool keep_title=false){
        if(!keep_title)Rect(0,0,640,70,IM_COL32(0,0,0,255));
        if(shade)Rect(3,73,634,306,IM_COL32(0,0,0,paused?112:168));
        Rect(0,70,640,3,frame_color);Rect(0,379,640,3,frame_color);
        Rect(0,73,3,306,frame_color);Rect(637,73,3,306,frame_color);
        Footer();if(!keep_title)Text(title,50,35,25,white,540,true);
    }
};

struct MenuHint {unsigned key;const char* label;};
void FooterPrompts(MenuCanvas& c,std::initializer_list<MenuHint> hints){
    float width=0;for(const auto& h:hints)width+=24+c.Width(h.label,11)+15;
    float x=(640-width+15)*.5f;
    for(const auto& h:hints){c.Icon(h.key,x,448,21);c.Text(h.label,x+24,453,11,muted);x+=24+c.Width(h.label,11)+15;}
}

void BeginMenu(const char* name,const ImGuiViewport* view,ImGuiWindowFlags extra=0){
    ImGui::SetNextWindowPos(view->Pos);ImGui::SetNextWindowSize(view->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    // Full-viewport artwork must not inherit the window border's inset clip.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.f);
    ImGui::Begin(name,nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
        ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoNav|extra);
    ImGui::PopStyleVar();
}
void EndMenu(){ImGui::End();ImGui::PopStyleVar();}
float revive_slide[2]{};
void DrawHealthBinding(MenuCanvas& c,bool keyboard,unsigned source,bool gesture,const char* binding,float x,float y,ImU32 color){
    constexpr float size=18.f;
    const float unit=c.sy/c.sx;
    const unsigned buttons[]={0,0x101,0x102,0x105,0x104};
    const unsigned icon=gesture?0x103:keyboard?(source<256?source:0):source<5?buttons[source]:0;
    const bool drawn=icon&&c.Icon(icon,x,y,size,color);
    if(gesture){
        if(!drawn){
            c.Rect(x+6*unit,y,6*unit,size,color);
            c.Rect(x,y+6,size*unit,6,color);
        }
        // Highlight the lower arm: the original atlas icon is an undirected pad.
        c.draw->AddTriangleFilled(c.Point(x+6*unit,y+12),c.Point(x+12*unit,y+12),c.Point(x+9*unit,y+16),color);
        c.Text("\xC3\x97" "2",x+20*unit,y+3,11,color,0,false,false);
    }else if(!drawn){
        const float width=std::max(size*unit,c.Width(binding,10)+6*unit);
        const auto a=c.Point(x,y),b=c.Point(x+width,y+size);
        c.draw->AddRectFilled(a,b,IM_COL32(28,35,32,((color>>IM_COL32_A_SHIFT)*190+127)/255),2*c.sy);
        c.draw->AddRect(a,b,color,2*c.sy,0,std::max(1.f,c.sy*.6f));
        c.Text(binding,x+(width-c.Width(binding,10))*.5f,y+4,10,color,0,false,false);
    }
}
void DrawReviveCountdown(MenuCanvas& c,unsigned slot,unsigned seconds){
    if(slot>=2||!seconds||seconds>10)return;
    const bool urgent=seconds<=3;
    const float pulse=.5f-.5f*static_cast<float>(std::cos(ImGui::GetTime()*(urgent?9.42477796077:6.28318530718)));
    const int edge_alpha=static_cast<int>((urgent?50.f:26.f)+(urgent?54.f:40.f)*pulse);
    const ImU32 edge=IM_COL32(150,12,8,edge_alpha),clear=IM_COL32(150,12,8,0);
    const float top=slot*240.f,bottom=top+240.f;
    // Four edge gradients leave the scene center clear and cannot tint the partner's view.
    c.draw->PushClipRect(c.Point(0,top),c.Point(640,bottom),false);
    c.draw->AddRectFilledMultiColor(c.Point(0,top),c.Point(48,bottom),edge,clear,clear,edge);
    c.draw->AddRectFilledMultiColor(c.Point(592,top),c.Point(640,bottom),clear,edge,edge,clear);
    c.draw->AddRectFilledMultiColor(c.Point(0,top),c.Point(640,top+32),edge,edge,clear,clear);
    c.draw->AddRectFilledMultiColor(c.Point(0,bottom-32),c.Point(640,bottom),clear,clear,edge,edge);
    const float y=120.f+slot*240.f;
    c.Rect(240,y-26,160,52,IM_COL32(0,0,0,145));
    c.Center("Revive time remaining",245,y-22,150,11,white);
    char timer[4];std::snprintf(timer,sizeof(timer),"%u",seconds);
    // Keep the urgent number readable at the dimmest point; never blink it off.
    const ImU32 number_color=urgent?IM_COL32(static_cast<int>(215+40*pulse),
        static_cast<int>(70+42*pulse),static_cast<int>(58+38*pulse),static_cast<int>(225+30*pulse)):white;
    c.Center(timer,245,y-8,150,28,number_color,true);
    c.draw->PopClipRect();
}
void DrawRevivePrompt(MenuCanvas& c,unsigned slot,bool split,bool available,unsigned source,const char* binding){
    auto& progress=revive_slide[slot];
    if(!available){progress=0;return;}
    progress=std::min(1.f,progress+std::clamp(ImGui::GetIO().DeltaTime,0.f,.1f)/.2f);
    const float remaining=1-progress;
    const float x=20+32*remaining*remaining*remaining,y=split?178.f+slot*240.f:418.f;
    const float key_width=source?std::clamp(c.Width(binding,11)+12,24.f,82.f):0;
    const float height=source?28.f:43.f;
    c.Rect(x,y,258,height,IM_COL32(0,0,0,145));
    c.Rect(x,y,2,height,IM_COL32(161,194,88,210));
    if(source){
        c.Rect(x+7,y+5,key_width,18,IM_COL32(98,112,101,160));
        c.Center(binding,x+9,y+7,key_width-4,11,white);
    }
    c.Text("Revive Partner",x+key_width+15,y+6,14,white,232-key_width,true);
    if(!source)c.Text("Assign Use health pack in Controls",x+15,y+26,10,muted,232);
}
void DrawCoopDivider(const ImGuiViewport* view){
    // Window content clipping must not leave a gap at the split-screen seam.
    auto* draw=ImGui::GetForegroundDrawList();
    const auto bounds=trial_graphics::ViewBounds(view->Size.x,view->Size.y);
    const float thickness=std::max(2.f,std::round(bounds.height/480.f*3.f));
    // Bias the strip down one original UI pixel to cover the lower seam edge.
    const float y=view->Pos.y+std::floor(view->Size.y*.5f)-std::floor(thickness*.5f)+std::round(bounds.height/480.f);
    draw->PushClipRect(view->Pos,{view->Pos.x+view->Size.x,view->Pos.y+view->Size.y},false);
    draw->AddRectFilled({view->Pos.x+bounds.x,y},{view->Pos.x+bounds.x+bounds.width,y+thickness},IM_COL32(0,0,0,255));
    draw->PopClipRect();
}
bool PointerMoved(){return ImGui::GetIO().MouseDelta.x!=0||ImGui::GetIO().MouseDelta.y!=0;}
bool UiHeld(){return ImGui::IsMouseDown(0)||ImGui::IsMouseDown(1)||ImGui::IsKeyDown(ImGuiKey_Enter)||
    ImGui::IsKeyDown(ImGuiKey_Space)||ImGui::IsKeyDown(ImGuiKey_Q)||ImGui::IsKeyDown(ImGuiKey_Escape)||ImGui::IsKeyDown(ImGuiKey_Delete);}

// Labels determine each hit region's width, just like the original horizontal
// footer. Scale the whole strip together so long localized labels still fit.
template<class Hover,class Activate>
void RowStrip(MenuCanvas& c,const char*const* labels,const bool* enabled,unsigned count,
              float top,unsigned selected,Hover hover,Activate activate){
    float total=0;constexpr float gap=18;
    for(unsigned i=0;i<count;++i)total+=c.Width(labels[i],16)+gap;
    const float fit=std::min(1.f,604.f/std::max(1.f,total)),height=16*fit;
    float x=(640-total*fit)*.5f;
    for(unsigned i=0;i<count;++i){
        const float width=(c.Width(labels[i],16)+gap)*fit;
        ImGui::PushID(int(i));ImGui::BeginDisabled(enabled&&!enabled[i]);
        const bool clicked=c.Hit("row",x,top,width,27);
        const bool hot=xbox_KeyboardMode()&&ImGui::IsItemHovered();
        if(hot&&PointerMoved())hover(i);
        if(clicked)activate(i);
        const bool chosen=selected==i||hot;
        if(chosen&&(!enabled||enabled[i]))c.Selection(x+2,top+2,width-4,23);
        c.Center(labels[i],x+gap*fit*.5f,top+5,width-gap*fit,height,
                 enabled&&!enabled[i]?disabled:chosen?white:muted);
        ImGui::EndDisabled();ImGui::PopID();
        x+=width;
        if(i+1<count)c.Rect(x-.5f,top+6,1,15*fit,muted);
    }
}
void FrontendAction(const TrialFrontendFrame& f,unsigned action,unsigned index=0){
    std::unique_lock lock(context_lock);
    const auto& s=f.source;
    if((!frontend_active&&!PanelOpen())||frontend.source.epoch!=s.epoch||frontend.source.owner!=s.owner)return;
    if(frontend_action.kind&&frontend_action.kind!=UC_HF_SELECT)return;
    if(action==UC_HF_ACTIVATE&&s.kind==UC_HF_LIST&&f.list_kind==1&&index<s.count&&
       !frontend.online_signed_in&&s.rows[index].enabled&&s.rows[index].callback==0x255360&&
       !std::strcmp(s.rows[index].label,"NewFrontEnd-Internet-2")){
        // Only unauthenticated entry needs the Guide; the guest owns an existing Live session.
        frontend_action={};frontend_events=0;native_confirm_generation=0;
        // Input polling can acquire context_lock; never take input_lock under it.
        lock.unlock();
        TrialOnlineGuideSetOpen(true);return;
    }
    if(action==UC_HF_BACK&&s.kind==UC_HF_LEVELS&&trial_coop::Requested()&&!trial_coop::Active())coop_menu.Cancel();
    if(action==UC_HF_ACTIVATE&&int(index)==trial_coop::CampaignRow(f))coop_menu.Cancel();
    frontend_action={s.epoch,s.screen,s.owner,0,0,action};
    if(action!=TRIAL_HF_CONTINUE){frontend_action.row=index<s.count?s.rows[index].row:0;frontend_action.index=index;}
    if(action!=UC_HF_SELECT)native_confirm_generation=0;
}
bool IsMainMenu(const TrialFrontendFrame& f){
    return f.source.kind==UC_HF_LIST&&f.list_kind==1;
}
bool QuitMatches(const TrialFrontendFrame& f){
    return IsMainMenu(f)&&f.source.epoch==quit_epoch&&f.source.owner==quit_origin.owner&&
        f.source.screen==quit_origin.screen;
}
void OpenQuit(const TrialFrontendFrame& f){
    std::lock_guard lock(context_lock);
    if(!TrialFrontendSupported(frontend)||!IsMainMenu(f)||frontend.source.epoch!=f.source.epoch||
       frontend.source.owner!=f.source.owner||context.kind!=1||
       context.owner!=f.source.owner||context.screen!=f.source.screen)return;
    quit_origin=context;quit_epoch=f.source.epoch;quit_open=true;quit_submitted=false;quit_selection=1;
    frontend_action={};frontend_events=0;++navigation_generation;
}
void CloseQuit(){
    quit_open=false;quit_submitted=false;frontend_events=0;++navigation_generation;
    TrialGraphicsInputChanged();
}
void OpenCoop(const TrialFrontendFrame& f){
    std::lock_guard lock(context_lock);
    if(!frontend_active||!IsMainMenu(f)||frontend.source.epoch!=f.source.epoch||
       frontend.source.owner!=f.source.owner||!coop_menu.Begin(frontend))return;
    coop_open=true;coop_pad[0]=coop_pad[1]={};coop_pad_events=0;frontend_events=0;frontend_action={};
    coop_preview_choice[0]=coop_preview_choice[1]=trial_coop::CharacterCount;
    native_confirm_generation=0;++navigation_generation;
}
void CloseCoop(){
    {std::lock_guard lock(context_lock);coop_menu.Cancel();coop_open=false;coop_pad_events=0;
        frontend_events=0;native_confirm_generation=0;++navigation_generation;}
    TrialGraphicsInputChanged();
}
void CoopUi(const ImGuiViewport* view){
    static TrialFrontendReleaseGate gate;
    const bool ready=gate.Accept(navigation_generation.load(),UiHeld());
    const bool confirm=TakeNativeConfirm(ready);
    bool close=false,submitted=false;
    trial_coop::MenuState state;
    {std::lock_guard lock(context_lock);
        const unsigned events=coop_pad_events.exchange(0);
        if(ready){
            if(ImGui::IsKeyPressed(ImGuiKey_F1,false))coop_menu.CycleDevice(0,1);
            else if(ImGui::IsKeyPressed(ImGuiKey_F2,false))coop_menu.CycleDevice(1,1);
            else if(events&(16u|(16u<<5))){
                const int port=(events&16)?0:1;
                const auto& layout=coop_menu.layout;
                if(layout.first==port||layout.second==port)coop_menu.CycleDevice(layout.first==port?0:1,1);
                else if(layout.KeyboardPlayer()>=0)coop_menu.Assign(unsigned(layout.KeyboardPlayer()),port);
            }else{
                const bool can_start=coop_menu.CanContinue();
                bool advance=false;
                for(unsigned player=0;player<2;++player){
                    const int port=coop_menu.layout.Port(player);
                    unsigned edge=0;
                    if(port>=0)edge=events>>(5*port);
                    else{
                        if(ImGui::IsKeyPressed(ImGuiKey_UpArrow)||ImGui::IsKeyPressed(ImGuiKey_LeftArrow))edge|=1;
                        if(ImGui::IsKeyPressed(ImGuiKey_DownArrow)||ImGui::IsKeyPressed(ImGuiKey_RightArrow)||ImGui::IsKeyPressed(ImGuiKey_Tab))edge|=2;
                        if(confirm)edge|=4;
                    }
                    if(edge&1)coop_menu.Move(player,-1);
                    if(edge&2)coop_menu.Move(player,1);
                    if(edge&8){if(coop_menu.ready[player])coop_menu.ready[player]=false;else close=true;}
                    else if(edge&4){
                        if(!player&&can_start)advance=true;
                        else coop_menu.Confirm(player);
                    }
                }
                if(!close&&advance)submitted=coop_menu.Submit(frontend,frontend_action);
            }
        }
        state=coop_menu;
    }
    if(ready&&(ImGui::IsMouseClicked(1,false)||ImGui::IsKeyPressed(ImGuiKey_Q,false)||ImGui::IsKeyPressed(ImGuiKey_Escape,false)))close=true;
    BeginMenu("Co-op character selection",view);MenuCanvas c(view);c.SettingsFrame(false,"CO-OP: SELECT CHARACTERS");
    c.Center("PLAYER 1",42,83,260,18,white,true);c.Center("PLAYER 2",338,83,260,18,white,true);
    c.Rect(319,88,1,273,IM_COL32(118,126,121,100));
    ImGui::BeginDisabled(!ready||submitted);
    bool ready_hovered[2]{};
    for(unsigned player=0;player<2;++player){
        const float x=player?338.f:42.f;
        ImGui::PushID(int(player));
        for(unsigned direction=0;direction<2;++direction){
            const float arrow_x=x+direction*222;
            if(c.Hit(direction?"next character":"previous character",arrow_x,265,38,30)){
                std::lock_guard lock(context_lock);coop_menu.Move(player,direction?1:-1);state=coop_menu;
            }
            if(ImGui::IsItemHovered())c.Selection(arrow_x,265,38,30);
            c.Arrow(arrow_x+19,280,direction!=0,white);
        }
        const float wheel=ImGui::GetIO().MouseWheel;
        if(ready&&!submitted&&wheel!=0&&ImGui::IsMouseHoveringRect(c.Point(x,105),c.Point(x+260,295))){
            std::lock_guard lock(context_lock);coop_menu.Move(player,wheel<0?1:-1);state=coop_menu;
        }
        char position[20];
        std::snprintf(position,sizeof(position),"%u / %u",state.choice[player]+1,trial_coop::CharacterCount);
        c.Center(position,x+190,108,68,11,muted);
        if(coop_preview_choice[player]!=state.choice[player]){
            coop_preview_choice[player]=state.choice[player];coop_preview_started[player]=ImGui::GetTime();
        }
        if(!trial_coop_preview::Draw(state.choice[player],c.Point(x+12,105),c.Point(x+248,264),ImGui::GetTime()-coop_preview_started[player]))
            c.Center("Preview unavailable",x+12,178,236,13,muted);
        const auto* label=trial_coop::CharacterName(state.choice[player]);
        c.Center(label,x+38,271,184,std::strlen(label)>16?14:18,white,true);
        c.Center("Input device",x,297,260,11,muted);
        ImGui::BeginDisabled(!state.connected);
        const bool previous=c.Hit("previous device",x,309,38,28);
        const bool cycle=c.Hit("input device",x+38,309,184,28);
        const bool next=c.Hit("next device",x+222,309,38,28);
        const bool hover=ImGui::IsMouseHoveringRect(c.Point(x,309),c.Point(x+260,337));
        if(previous||cycle||next||(ready&&!submitted&&hover&&wheel!=0)){
            std::lock_guard lock(context_lock);
            coop_menu.CycleDevice(player,previous||wheel>0?-1:1);state=coop_menu;
        }
        if(state.connected){
            if(hover)c.Selection(x,309,260,28);
            c.Arrow(x+19,323,false,white);c.Arrow(x+241,323,true,white);
        }
        ImGui::EndDisabled();
        ImGui::BeginDisabled(!state.Present(state.layout.Port(player)));
        if(c.Hit("ready player",x+24,340,212,27)){
            std::lock_guard lock(context_lock);coop_menu.Confirm(player);state=coop_menu;
        }
        ready_hovered[player]=ImGui::IsItemHovered();
        ImGui::EndDisabled();ImGui::PopID();
    }
    // Either card can swap both devices and clear both ready marks this frame.
    for(unsigned player=0;player<2;++player){
        const float x=player?338.f:42.f;
        const int port=state.layout.Port(player);
        const bool present=state.Present(port);
        const char* device=port<0?"Keyboard and mouse":port==0?"Controller 1":"Controller 2";
        if(!present)device=port==0?"Connect the first controller":"Connect the second controller";
        c.Center(device,x+38,316,184,14,present?white:muted);
        if(state.ready[player]||ready_hovered[player])c.Selection(x+24,340,212,27);
        c.Center(state.ready[player]?"Cancel ready":"Ready",x+24,345,212,13,state.ready[player]?white:muted);
    }
    const char* labels[]={"Back","Continue"};
    const bool enabled[]={true,state.CanContinue()};
    RowStrip(c,labels,enabled,2,398,2,[](unsigned){},[&](unsigned i){
        if(!ready||submitted)return;
        if(i==0){close=true;return;}
        std::lock_guard lock(context_lock);
        submitted=coop_menu.Submit(frontend,frontend_action);
    });
    c.Center(state.CanContinue()?"Player 1 can now continue":"F1 / F2 change the input device for Player 1 / Player 2",30,427,580,11,muted);
    if(!state.connected)FooterPrompts(c,{{13,"Ready"},{VK_RBUTTON,"Back"}});
    else if(state.layout.KeyboardPlayer()>=0)
        FooterPrompts(c,{{0x104,"Change device"},{13,""},{0x101,"Ready"},{VK_RBUTTON,""},{0x102,"Back"}});
    else FooterPrompts(c,{{0x103,"Navigate"},{0x104,"Change device"},{0x101,state.CanContinue()?"Continue":"Ready"},{0x102,"Back"}});
    ImGui::EndDisabled();EndMenu();
    if(submitted){
        {std::lock_guard lock(context_lock);coop_open=false;coop_pad_events=0;frontend_events=0;
            native_confirm_generation=0;++navigation_generation;}
        TrialGraphicsInputChanged();
    }else if(close)CloseCoop();
}
void QuitUi(const ImGuiViewport* view){
    static TrialFrontendReleaseGate gate;
    const bool ready=!quit_submitted&&gate.Accept(navigation_generation.load(),UiHeld());
    const unsigned events=frontend_events.exchange(0);
    const bool confirm=TakeNativeConfirm(ready);
    BeginMenu("Quit to desktop",view);MenuCanvas canvas(view);canvas.SettingsFrame(false,"QUIT TO DESKTOP");
    canvas.Center("Are you sure you want to quit?",40,165,560,24,white,true);
    ImGui::BeginDisabled(!ready);
    auto activate=[&](unsigned choice){
        if(!ready)return;
        if(choice){CloseQuit();return;}
        // Use the same window-thread shutdown as closing the game window:
        // WM_CLOSE -> WM_DESTROY -> the app loop's kernel::Shutdown.
        {std::lock_guard lock(context_lock);
            if(!TrialFrontendSupported(frontend)||!QuitMatches(frontend)||!SameMenu(context,quit_origin))return;}
        if(PostMessageW(static_cast<HWND>(app::Window()),WM_CLOSE,0,0))quit_submitted=true;
    };
    if(ready){
        if((events&3)||ImGui::IsKeyPressed(ImGuiKey_LeftArrow)||ImGui::IsKeyPressed(ImGuiKey_RightArrow)||
           ImGui::IsKeyPressed(ImGuiKey_UpArrow)||ImGui::IsKeyPressed(ImGuiKey_DownArrow)||ImGui::IsKeyPressed(ImGuiKey_Tab))
            quit_selection=1-quit_selection;
        const bool back=(events&8)||ImGui::IsMouseClicked(1,false)||ImGui::IsKeyPressed(ImGuiKey_Q,false)||ImGui::IsKeyPressed(ImGuiKey_Escape,false);
        if(back)CloseQuit();
        else if((events&4)||confirm)activate(quit_selection);
    }
    const char* labels[]={"Yes","No"};
    RowStrip(canvas,labels,nullptr,2,257,quit_selection,[&](unsigned i){quit_selection=i;},
        [&](unsigned i){if(quit_open&&!quit_submitted)activate(i);});
    if(xbox_KeyboardMode())FooterPrompts(canvas,{{13,"Select"},{VK_RBUTTON,"Back"}});
    else FooterPrompts(canvas,{{0x103,"Navigate"},{0x101,"Select"},{0x102,"Back"}});
    ImGui::EndDisabled();EndMenu();
}
void ConfirmationUi(const TrialFrontendFrame& f,const ImGuiViewport* view,bool interactive=true){
    static uint64_t epoch=0;static unsigned selection=1;static TrialFrontendReleaseGate gate;
    if(epoch!=f.source.epoch){epoch=f.source.epoch;selection=1;}
    const bool ready=interactive&&gate.Accept(navigation_generation.load(),UiHeld());
    const unsigned events=interactive?frontend_events.exchange(0):0;
    const bool confirm=TakeNativeConfirm(ready);
    BeginMenu("Original confirmation",view);MenuCanvas c(view);
    c.SettingsFrame(f.pause_dialog,f.pause_dialog?TrialFrontendPauseTitle(f.source.rows[0].callback):"DELETE PROFILE");
    if(f.pause_dialog)c.Text(f.dialog_message,56,115,16,white,528);
    else{
        c.Rect(3,73,634,306,IM_COL32(0,0,0,255));
        c.Center("Delete this saved profile?",40,139,560,24,white,true);
        c.Center(f.delete_name,40,190,560,22,IM_COL32(237,212,166,255));
        c.Center("This cannot be undone.",40,224,560,13,muted);
    }
    ImGui::BeginDisabled(!ready);
    auto activate=[&](unsigned i){if(ready&&f.source.rows[i].enabled)FrontendAction(f,UC_HF_ACTIVATE,i);};
    if(ready){
        if((events&3)||ImGui::IsKeyPressed(ImGuiKey_LeftArrow)||ImGui::IsKeyPressed(ImGuiKey_RightArrow)||
           ImGui::IsKeyPressed(ImGuiKey_UpArrow)||ImGui::IsKeyPressed(ImGuiKey_DownArrow)||ImGui::IsKeyPressed(ImGuiKey_Tab))selection=1-selection;
        const bool back=(events&8)||ImGui::IsMouseClicked(1,false)||ImGui::IsKeyPressed(ImGuiKey_Q,false)||ImGui::IsKeyPressed(ImGuiKey_Escape,false);
        if(back)FrontendAction(f,UC_HF_BACK);
        else if((events&4)||confirm)activate(selection);
    }
    const char* labels[]={f.labels[0][0]?f.labels[0]:"Yes",f.labels[1][0]?f.labels[1]:"No"};
    const bool enabled[]={f.source.rows[0].enabled!=0,f.source.rows[1].enabled!=0};
    if(f.pause_dialog){
        // Match the pause list's full-width mouse targets; the guest still owns both choices.
        for(unsigned i=0;i<2;++i){
            const float y=190.f+30.f*i;
            ImGui::PushID(int(i));ImGui::BeginDisabled(!enabled[i]);
            if(c.Hit("row",48,y-2,384,30))activate(i);
            const bool hot=ImGui::IsItemHovered();
            if(hot&&PointerMoved())selection=i;
            if(enabled[i]&&(selection==i||hot))c.Selection(48,y,384,11);
            c.Text(labels[i],56,y+2,14,!enabled[i]?disabled:selection==i||hot?white:muted,360);
            ImGui::EndDisabled();ImGui::PopID();
        }
    }else RowStrip(c,labels,enabled,2,275,selection,[&](unsigned i){selection=i;},activate);
    if(xbox_KeyboardMode())FooterPrompts(c,{{13,"Select"},{VK_RBUTTON,"Cancel"}});
    else FooterPrompts(c,{{0x103,"Navigate"},{0x101,"Select"},{0x102,"Back"}});
    ImGui::EndDisabled();EndMenu();
}
void ObjectivesUi(const TrialFrontendFrame& f,const ImGuiViewport* view,bool interactive=true){
    static TrialFrontendReleaseGate gate;
    const bool ready=interactive&&gate.Accept(navigation_generation.load(),UiHeld());
    const unsigned events=interactive?frontend_events.exchange(0):0;
    const bool confirm=TakeNativeConfirm(ready);
    if(ready){
        if((events&8)||confirm||ImGui::IsMouseClicked(1,false)||ImGui::IsKeyPressed(ImGuiKey_Escape,false)||ImGui::IsKeyPressed(ImGuiKey_Q,false))
            FrontendAction(f,UC_HF_BACK);
        else if((events&1)||ImGui::IsKeyPressed(ImGuiKey_UpArrow)||ImGui::GetIO().MouseWheel>0)
            FrontendAction(f,UC_HF_LEFT);
        else if((events&2)||ImGui::IsKeyPressed(ImGuiKey_DownArrow)||ImGui::GetIO().MouseWheel<0)
            FrontendAction(f,UC_HF_RIGHT);
    }
    BeginMenu("Mission objectives",view);MenuCanvas c(view);
    // Original content has live counters and medal widgets; only replace its chrome.
    c.Rect(0,0,640,70,IM_COL32(0,0,0,255));c.Text("OBJECTIVES",50,35,25,white,540,true);
    c.Rect(0,70,640,3,frame_color);c.Rect(0,73,3,306,frame_color);c.Rect(637,73,3,306,frame_color);c.Footer();
    ImGui::BeginDisabled(!ready);
    const char* labels[]={"Scroll up","Back","Scroll down"};const bool enabled[]={true,true,true};
    const unsigned actions[]={UC_HF_LEFT,UC_HF_BACK,UC_HF_RIGHT};
    RowStrip(c,labels,enabled,3,398,3,[](unsigned){},[&](unsigned i){if(ready)FrontendAction(f,actions[i]);});
    if(xbox_KeyboardMode())FooterPrompts(c,{{38,"Scroll up"},{40,"Scroll down"},{VK_RBUTTON,"Back"}});
    else FooterPrompts(c,{{0x103,"Navigate"},{0x102,"Back"}});
    ImGui::EndDisabled();EndMenu();
}
void FrontendUi(const TrialFrontendFrame& f,const ImGuiViewport* view,bool interactive=true){
    const auto& src=f.source;
    const bool multiplayer_levels=src.kind==TRIAL_HF_MULTILEVELS;
    const bool levels=src.kind==UC_HF_LEVELS||multiplayer_levels;
    const bool profiles=src.kind==UC_HF_PROFILES;
    const bool rewards=src.kind==UC_HF_REWARD_BROWSER;
    // Graphics belongs to Options in both the front end and pause flow. Keep
    // the original main/pause rows instead of adding a second shortcut there.
    const bool graphics=src.kind==UC_HF_LIST&&f.list_kind==3;
    const bool multiplayer_hub=src.kind==UC_HF_LIST&&(f.list_kind==8||f.list_kind==9);
    const bool main=IsMainMenu(f);
    const int campaign=main?trial_coop::CampaignRow(f):-1;
    const bool coop=main&&trial_coop::Available()&&campaign>=0;
    const bool dlc=main&&!roll_call::Installed().empty();
    const unsigned cheats_row=src.count+unsigned(coop);
    unsigned rows[24]{},count=0;
    for(unsigned i=0;i<src.count;++i){
        rows[count++]=i;
        if(coop&&int(i)==campaign)rows[count++]=src.count;
    }
    if(main){
        rows[count++]=cheats_row;
        if(dlc)rows[count++]=cheats_row+1;
        rows[count++]=cheats_row+1+unsigned(dlc);
    }
    else for(unsigned i=0,n=profiles?3:graphics?3:0;i<n;++i)rows[count++]=src.count+i;
    static uint64_t last_epoch=0;static unsigned focus=0,profile_slot=0;static TrialFrontendReleaseGate gate;
    if(last_epoch!=src.epoch){
        last_epoch=src.epoch;profile_slot=src.selected;focus=0;
        for(unsigned i=0;i<count;++i)if(rows[i]==src.selected)focus=i;
    }
    const bool ready=interactive&&gate.Accept(navigation_generation.load(),UiHeld());
    focus=std::min(focus,count-1);
    auto choose=[&](unsigned i){if(!ready||quit_open)return;focus=i;i=rows[i];if(i<src.count&&src.rows[i].enabled){profile_slot=i;FrontendAction(f,UC_HF_SELECT,i);}};
    auto remove_profile=[&](){if(profiles&&(f.profile_delete_mask&(1u<<profile_slot)))FrontendAction(f,TRIAL_HF_DELETE,profile_slot);};
    auto activate=[&](unsigned i){
        i=rows[i]; // Visible order differs from the guest callback identities only on Main Menu.
        if(!ready||quit_open||(i<src.count&&!src.rows[i].enabled))return;
        if(profiles&&i>=src.count){
            if(i==src.count+1)remove_profile();
            else if(i==src.count+2)FrontendAction(f,UC_HF_BACK);
            else if(profile_slot<src.count&&src.rows[profile_slot].enabled)FrontendAction(f,UC_HF_ACTIVATE,profile_slot);
            return;
        }
        if(coop&&i==src.count){OpenCoop(f);return;}
        if(main&&i==cheats_row+1+unsigned(dlc)){OpenQuit(f);return;}
        const bool controls=graphics&&i<src.count&&
            !std::strcmp(src.rows[i].label,"NewFrontEnd-ControllerOptions-1");
        if((graphics&&(i>=src.count||controls))||(main&&i>=cheats_row)){
            std::lock_guard lock(context_lock);
            if(frontend_active&&frontend.source.epoch==src.epoch&&context.owner==src.owner&&
               context.screen==src.screen&&context.kind==f.list_kind){
                opened=context;settings_page=main?(i==cheats_row?3:5):controls?1:i==src.count+2?4:i==src.count+1?2:0;cheats_epoch=src.epoch;open_requested=true;
            }
        }else FrontendAction(f,UC_HF_ACTIVATE,i);
    };
    const unsigned events=interactive?frontend_events.exchange(0):0;
    const bool confirm=TakeNativeConfirm(ready);
    if(ready){
        if((events&1)||ImGui::IsKeyPressed(ImGuiKey_LeftArrow)||ImGui::IsKeyPressed(ImGuiKey_UpArrow))choose((focus+count-1)%count);
        if((events&2)||ImGui::IsKeyPressed(ImGuiKey_RightArrow)||ImGui::IsKeyPressed(ImGuiKey_DownArrow)||ImGui::IsKeyPressed(ImGuiKey_Tab))choose((focus+1)%count);
        if((events&4)||confirm)activate(focus);
        if(!quit_open&&((events&8)||ImGui::IsMouseClicked(1,false)||ImGui::IsKeyPressed(ImGuiKey_Q,false)||ImGui::IsKeyPressed(ImGuiKey_Escape,false)))FrontendAction(f,UC_HF_BACK);
        if(levels&&!multiplayer_levels&&((events&128)||ImGui::IsKeyPressed(ImGuiKey_D,false)))FrontendAction(f,UC_HF_DIFFICULTY);
        if(levels&&!multiplayer_levels&&((events&64)||ImGui::IsKeyPressed(ImGuiKey_R,false)))FrontendAction(f,UC_HF_REWARDS);
        if(profiles&&ImGui::IsKeyPressed(ImGuiKey_Delete,false))remove_profile();
    }
    BeginMenu("Game menu rows",view);MenuCanvas canvas(view);
    // Keep the original title and moving panel, covering only its old footer.
    const float top=levels||profiles||rewards?382.f:std::clamp(f.row_top-5.f,379.f,400.f);
    canvas.Footer(top);
    ImGui::BeginDisabled(!ready||quit_open);
    if(profiles){
        canvas.SettingsFrame(false,"SELECT PROFILE");
        for(unsigned i=0;i<src.count;++i){
            const float y=100.f+30.f*i;ImGui::PushID(int(i));
            ImGui::BeginDisabled(!src.rows[i].enabled);
            if(canvas.Hit("profile",50,y,320,27))activate(i);
            if(ImGui::IsItemHovered()&&PointerMoved())choose(i);
            if(profile_slot==i)canvas.Selection(50,y,320,27);
            canvas.Text(f.labels[i],61,y+6,15,src.rows[i].enabled?white:muted,298,false,false);
            ImGui::EndDisabled();ImGui::PopID();
        }
        canvas.Text("Select a profile to continue, or choose an empty slot to create one.",61,340,11,muted,300);
        const char* labels[]={"Select","Delete profile","Back"};
        const bool enabled[]={src.rows[profile_slot].enabled!=0,(f.profile_delete_mask&(1u<<profile_slot))!=0,true};
        RowStrip(canvas,labels,enabled,3,398,focus>=src.count?focus-src.count:3,
            [&](unsigned i){choose(src.count+i);},[&](unsigned i){activate(src.count+i);});
    }else if(rewards){
        const unsigned page=src.selected/TrialRewardsPerPage,pages=(src.count+TrialRewardsPerPage-1)/TrialRewardsPerPage;
        for(unsigned slot=0;slot<TrialRewardsPerPage&&page*TrialRewardsPerPage+slot<src.count;++slot){
            const unsigned index=page*TrialRewardsPerPage+slot;const auto r=TrialLevelBounds(slot,TrialRewardsPerPage);
            ImGui::PushID(int(index));
            if(canvas.Hit("reward",r.x,r.y,r.w,r.h))activate(index);
            if(ImGui::IsItemHovered()&&PointerMoved())choose(index);
            ImGui::PopID();
        }
        const char* labels[]={"Previous","Back","Next"};
        const bool enabled[]={page>0,true,page+1<pages};
        RowStrip(canvas,labels,enabled,3,398,3,[](unsigned){},[&](unsigned i){
            if(i==1)FrontendAction(f,UC_HF_BACK);
            else choose((i==0?page-1:page+1)*TrialRewardsPerPage);
        });
        canvas.Center(f.labels[src.selected],50,432,540,12,muted);
        if(ready&&ImGui::GetIO().MouseWheel!=0){
            if(ImGui::GetIO().MouseWheel<0&&page+1<pages)choose((page+1)*TrialRewardsPerPage);
            else if(ImGui::GetIO().MouseWheel>0&&page)choose((page-1)*TrialRewardsPerPage);
        }
    }else if(levels){
        if(!multiplayer_levels&&trial_coop::Requested()){
            // Keep the original mission panel, but identify the selected campaign mode.
            canvas.Rect(0,0,640,62,IM_COL32(0,0,0,255));
            canvas.Text("CO-OP: SELECT LEVEL",50,35,25,white,540,true);
        }
        for(unsigned i=0;i<src.count;++i){
            auto r=TrialLevelBounds(i,src.count);ImGui::PushID(int(i));
            if(canvas.Hit("level",r.x,r.y,r.w,r.h))activate(i);
            if(ImGui::IsItemHovered()&&PointerMoved())choose(i);
            ImGui::PopID();
        }
        if(multiplayer_levels){
            const char* labels[]={"Back","Select"};const bool enabled[]={true,src.rows[src.selected].enabled!=0};
            RowStrip(canvas,labels,enabled,2,398,2,[](unsigned){},[&](unsigned i){FrontendAction(f,i?UC_HF_ACTIVATE:UC_HF_BACK,src.selected);});
        }else{
            const char* labels[]={"Back","Difficulty","Rewards","Deploy"};
            const bool enabled[]={true,true,(src.level_actions&2)!=0,true};
            const unsigned actions[]={UC_HF_BACK,UC_HF_DIFFICULTY,UC_HF_REWARDS,UC_HF_ACTIVATE};
            RowStrip(canvas,labels,enabled,4,398,4,[](unsigned){},[&](unsigned i){FrontendAction(f,actions[i],src.selected);});
        }
        canvas.Center(f.labels[src.selected],40,432,560,12,muted);
    }else{
        const char* labels[24]{};bool enabled[24]{};
        for(unsigned i=0;i<count;++i){
            const unsigned row=rows[i];
            labels[i]=row>=src.count?(main?(coop&&row==src.count?"Co-op":row==cheats_row?"Cheats":dlc&&row==cheats_row+1?"Roll Call DLC":"Quit to desktop"):row==src.count?"Graphics":row==src.count+1?"Language":"Gameplay"):
                graphics&&!std::strcmp(src.rows[row].label,"NewFrontEnd-ControllerOptions-1")?"Controls":f.labels[row];
            enabled[i]=row>=src.count||src.rows[row].enabled;
        }
        if(xbox_KeyboardMode()||main||graphics){
            const char* title=TrialFrontendDifficulty(src)?"DIFFICULTY":main?"MAIN MENU":f.list_kind==2?"PAUSED":f.list_kind==7?"MISSION FAILED":"OPTIONS";
            // Mission Failed already has authored scene shading over its death sequence.
            canvas.SettingsFrame((src.source_kind&0x80000000u)!=0,title,f.list_kind!=7,multiplayer_hub);
            // Match the old mouse frontend's roomy vertical rows and fading highlight.
            const float step=std::min(26.f,264.f/std::max(1u,count));
            for(unsigned i=0;i<count;++i){
                const float y=103.f+step*i;
                ImGui::PushID(int(i));ImGui::BeginDisabled(!enabled[i]);
                if(canvas.Hit("row",48,y-2,384,step))activate(i);
                const bool hot=xbox_KeyboardMode()&&ImGui::IsItemHovered();
                if(hot&&PointerMoved())choose(i);
                if(enabled[i]&&focus==i)canvas.Selection(48,y,384,11);
                canvas.Text(labels[i],56,y+2,14,!enabled[i]?disabled:focus==i?white:muted,360);
                ImGui::EndDisabled();ImGui::PopID();
            }
        }else RowStrip(canvas,labels,enabled,count,top+9,focus,choose,activate);
    }
    if(xbox_KeyboardMode()){
        if(multiplayer_levels)FooterPrompts(canvas,{{1,"Select"},{13,"Select"},{VK_RBUTTON,"Back"}});
        else if(levels)FooterPrompts(canvas,{{1,"Deploy"},{'D',"Difficulty"},{'R',"Rewards"},{VK_RBUTTON,"Back"}});
        else FooterPrompts(canvas,{{1,"Select"},{13,"Select"},{VK_RBUTTON,"Back"}});
    }else if(levels)FooterPrompts(canvas,{{0x101,"Deploy"},{0x105,"Difficulty"},{0x104,"Rewards"},{0x102,"Back"}});
    else FooterPrompts(canvas,{{0x103,"Navigate"},{0x101,"Select"},{0x102,"Back"}});
    ImGui::EndDisabled();EndMenu();
}

int NameCharacter(ImGuiInputTextCallbackData* data){
    const unsigned c=data->EventChar;
    return !((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c==' ');
}
void NameUi(const TrialFrontendFrame& f,const ImGuiViewport* view,bool interactive=true){
    static uint64_t epoch=0,generation=0;static uint32_t owner=0;static char text[16]{};
    static bool focus_text=true;static TrialFrontendReleaseGate gate;
    if(epoch!=f.source.epoch||owner!=f.source.owner||generation!=navigation_generation.load()){
        epoch=f.source.epoch;owner=f.source.owner;generation=navigation_generation.load();
        std::memcpy(text,f.name,sizeof(text));text[15]=0;focus_text=true;
    }
    // Release the key/click that opened this page before accepting characters;
    // once acquired, Q and Space are ordinary name text, never Back shortcuts.
    const bool ready=interactive&&gate.Accept(navigation_generation.load(),UiHeld());
    if(!ready)TakeNativeConfirm(false);
    BeginMenu("Create profile",view);MenuCanvas c(view);c.SettingsFrame(false,"CREATE PROFILE");
    // The original on-screen keyboard remains authoritative for controllers.
    // On PC cover its keys; only the submitted text reaches its validator.
    c.Rect(3,73,634,306,IM_COL32(0,0,0,255));
    c.Text("PROFILE NAME",80,133,15,IM_COL32(237,212,166,255),480);
    c.Selection(76,176,488,40);c.Line(80,217,480);
    c.Text("Up to 15 letters, numbers or spaces.",80,236,12,muted,480);
    c.Text(f.name_error,80,277,13,IM_COL32(237,212,166,255),480);
    ImGui::BeginDisabled(!ready);
    auto submit=[&](unsigned kind){TrialFrontendNameAction(f,kind,text);if(kind!=UC_HF_SELECT)focus_text=true;};
    ImGui::PushFont(c.Font());ImGui::SetWindowFontScale(16*c.sy/c.Font()->FontSize);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(4*c.sy,6*c.sy));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0);ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,0);
    ImGui::PushStyleColor(ImGuiCol_FrameBg,ImVec4(0,0,0,0));ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(.94f,.95f,.94f,1));
    ImGui::SetCursorScreenPos(c.Point(80,180));ImGui::SetNextItemWidth(480*c.sx);
    if(ready&&focus_text){ImGui::SetKeyboardFocusHere();focus_text=false;}
    char previous[16];std::memcpy(previous,text,sizeof(previous));
    const bool entered=ImGui::InputText("##profile name",text,sizeof(text),
        ImGuiInputTextFlags_EnterReturnsTrue|ImGuiInputTextFlags_CallbackCharFilter,NameCharacter);
    ImGui::PopStyleColor(2);ImGui::PopStyleVar(3);ImGui::SetWindowFontScale(1);ImGui::PopFont();
    // Old-page Enter events can still reach ImGui after its queued key-up;
    // only an Enter received by this name page may commit the text.
    if(entered){
        if(TakeNativeConfirm(ready))submit(UC_HF_ACTIVATE);
        else focus_text=true;
    }
    else if(std::memcmp(previous,text,sizeof(text)))submit(UC_HF_SELECT);
    const char* labels[]={"Create profile","Cancel"};
    RowStrip(c,labels,nullptr,2,395,2,[](unsigned){},[&](unsigned i){submit(i?UC_HF_BACK:UC_HF_ACTIVATE);});
    FooterPrompts(c,{{13,"Create profile"},{VK_RBUTTON,"Cancel"}});
    if(ready&&(ImGui::IsMouseClicked(1,false)||ImGui::IsKeyPressed(ImGuiKey_Escape,false)))submit(UC_HF_BACK);
    if(interactive)frontend_events=0;ImGui::EndDisabled();EndMenu();
}

void FinishGraphics(){
    if(rc_menu.panel!=RollCallMenu::Graphics){Close();return;}
    confirm_back=reticle_page=false;
    RollCallPanel(RollCallMenu::Options);
}
void RequestBack(){
    if(confirm_back){confirm_back=false;++navigation_generation;frontend_events=0;}
    else if(Dirty()){confirm_back=true;++navigation_generation;frontend_events=0;}
    else FinishGraphics();
}

int SettingRow(MenuCanvas& c,const char* label,const char* value,unsigned index,unsigned& focus,int key_delta,
               float step=18,float top=90,bool toggle_row=false){
    const float y=top+index*step;
    ImGui::PushID(int(index));
    const bool clicked=c.Hit("setting",50,y,540,std::min(18.f,step));
    const bool hot=ImGui::IsItemHovered();
    if(hot&&PointerMoved())focus=index;
    int delta=focus==index?key_delta:0;
    if(clicked){
        focus=index;
        const float x=(ImGui::GetIO().MousePos.x-c.origin.x)/c.sx;
        // Binary cheat rows toggle anywhere. Other settings keep label-only selection.
        if(toggle_row||x>=376)delta=x<408?-1:1;
    }
    const bool selected=focus==index;
    if(selected)c.Selection(50,y,540,std::min(18.f,step));
    c.Text(label,61,y+2,13,selected?white:muted,304);
    c.Arrow(391,y+9,false,selected||hot?white:muted);
    c.Text(value,418,y+2,13,selected?white:muted,124);
    c.Arrow(555,y+9,true,selected||hot?white:muted);
    if(delta)message.clear();
    ImGui::PopID();return delta;
}

void GameplayUi(const ImGuiViewport* view,bool paused){
    BeginMenu("Burner gameplay",view);MenuCanvas canvas(view);canvas.SettingsFrame(paused,"GAMEPLAY");
    static TrialFrontendReleaseGate gate;static uint64_t epoch=0;static unsigned focus=0;
    const auto generation=navigation_generation.load();
    if(epoch!=generation){epoch=generation;focus=0;}
    const bool ready=gate.Accept(generation,UiHeld());
    const unsigned events=frontend_events.exchange(0);
    const bool confirm=TakeNativeConfirm(ready)||(ready&&(events&4));
    const bool back=ready&&((events&8)||ImGui::IsMouseClicked(1,false)||ImGui::IsKeyPressed(ImGuiKey_Q,false)||ImGui::IsKeyPressed(ImGuiKey_Escape,false));
    if(ready&&((events&3)||ImGui::IsKeyPressed(ImGuiKey_UpArrow)||ImGui::IsKeyPressed(ImGuiKey_DownArrow)||ImGui::IsKeyPressed(ImGuiKey_Tab)))focus=1-focus;
    const int direction=ready&&((events&(16|32))||ImGui::IsKeyPressed(ImGuiKey_LeftArrow)||ImGui::IsKeyPressed(ImGuiKey_RightArrow)||confirm)?1:0;
    ImGui::BeginDisabled(!ready);
    const bool enabled=trial_health::enabled;
    if(SettingRow(canvas,"Stored health packs",enabled?"On":"Off",0,focus,direction,26,110))trial_health::Apply(!enabled,message);
    canvas.Text("Pack limit follows mission difficulty: Rookie 3, Veteran 2, Elite / Terror 1.",61,160,14,white,518);
    canvas.Text("Off restores direct medic healing and disables stored packs, partner healing and revives.",61,212,14,white,518);
    canvas.Text("Applies to single-player and both co-op players. Each mission starts with one pack when enabled.",61,274,12,muted,518);
    canvas.Text("With packs Off, a co-op death ends the mission.",61,330,12,muted,518);
    const char* labels[]={"Back"};
    RowStrip(canvas,labels,nullptr,1,398,focus?0:1,[&](unsigned){focus=1;},[&](unsigned){if(ready)Close();});
    if(back||(confirm&&focus))Close();
    canvas.Center(message.c_str(),30,429,580,11,muted);
    if(xbox_KeyboardMode())FooterPrompts(canvas,{{VK_LEFT,"Change"},{VK_RIGHT,"Change"},{VK_RBUTTON,"Back"}});
    else FooterPrompts(canvas,{{0x103,"Navigate"},{0x101,"Change"},{0x102,"Back"}});
    ImGui::EndDisabled();EndMenu();
}

void OriginalSettingsUi(const TrialFrontendFrame& f,const ImGuiViewport* view,bool interactive=true){
    const auto& src=f.source;
    const bool audio=f.list_kind==4,setup=f.list_kind==10;
    const unsigned count=src.count+(audio?1u:0u);
    const unsigned total=count+(setup?2u:1u);
    static uint32_t owner=0;static uint64_t epoch=0;static unsigned focus=0;static TrialFrontendReleaseGate gate;
    if(owner!=src.owner||(setup&&epoch!=src.epoch)){owner=src.owner;focus=src.selected;}
    epoch=src.epoch;focus=std::min(focus,total-1);
    const unsigned previous_focus=focus;
    const bool ready=interactive&&gate.Accept(navigation_generation.load(),UiHeld()||(setup&&ImGui::IsKeyDown(ImGuiKey_F)));
    const unsigned events=interactive?frontend_events.exchange(0):0;
    const bool confirm=TakeNativeConfirm(ready)||(ready&&(events&4));
    if(ready){
        if((events&1)||ImGui::IsKeyPressed(ImGuiKey_UpArrow))focus=(focus+total-1)%total;
        if((events&2)||ImGui::IsKeyPressed(ImGuiKey_DownArrow)||ImGui::IsKeyPressed(ImGuiKey_Tab))focus=(focus+1)%total;
        if((events&8)||ImGui::IsMouseClicked(1,false)||ImGui::IsKeyPressed(ImGuiKey_Q,false)||ImGui::IsKeyPressed(ImGuiKey_Escape,false))FrontendAction(f,UC_HF_BACK);
        if(focus>=count&&confirm)FrontendAction(f,setup&&focus==count?unsigned(TRIAL_HF_CONTINUE):unsigned(UC_HF_BACK));
        if(setup&&ImGui::IsKeyPressed(ImGuiKey_F,false))FrontendAction(f,TRIAL_HF_CONTINUE);
    }
    const int direction=ready?((events&16)||ImGui::IsKeyPressed(ImGuiKey_LeftArrow)?-1:
        (events&32)||ImGui::IsKeyPressed(ImGuiKey_RightArrow)||confirm?1:0):0;
    BeginMenu("Original settings",view);MenuCanvas canvas(view);
    canvas.SettingsFrame((src.source_kind&0x80000000u)!=0,f.list_kind==4?"AUDIO":f.list_kind==6?"GAME OPTIONS":"GENERAL",true,setup);
    if(setup){
        std::string help;unsigned lines=0;const char* begin=f.setup_help;const char* end=begin+std::strlen(begin);
        while(begin<end){
            const char* next=canvas.Font()->CalcWordWrapPositionA(14*canvas.sy/canvas.Font()->FontSize,begin,end,518*canvas.sx);
            if(next<=begin)next=begin+1;
            if(lines++)help+='\n';help.append(begin,next);begin=next;
            while(begin<end&&(*begin==' '||*begin=='\n'||*begin=='\r'))++begin;
        }
        canvas.Text(help.c_str(),61,100,std::min(14.f,64.f/std::max(1u,lines)),white,518,false,false);
    }
    ImGui::BeginDisabled(!ready);
    const float step=setup?32.f:std::min(26.f,240.f/std::max(1u,count));
    for(unsigned i=0;i<src.count;++i){
        ImGui::BeginDisabled(!src.rows[i].enabled);
        const int delta=SettingRow(canvas,f.labels[i],f.values[i],i,focus,direction,step,setup?185.f:103.f);
        const unsigned action=delta<0?UC_HF_LEFT:UC_HF_RIGHT;
        const unsigned mask=delta<0?UC_HF_ROW_LEFT:UC_HF_ROW_RIGHT;
        if(ready&&delta&&src.rows[i].enabled&&(src.rows[i].actions&mask))FrontendAction(f,action,i);
        ImGui::EndDisabled();
    }
    if(setup&&ready&&focus<src.count&&focus!=previous_focus&&src.rows[focus].enabled)FrontendAction(f,UC_HF_SELECT,focus);
    if(audio){
        const auto mode=trial_audio::requested.load();
        const int delta=SettingRow(canvas,"Speaker output",trial_audio::Name(mode),src.count,focus,direction,step,103);
        if(ready&&delta)trial_audio::Apply((mode+(delta>0?1u:2u))%3,message);
        char status[160];std::snprintf(status,sizeof(status),"%s: %s",trial_language::Ui("Active output"),trial_language::Ui(trial_audio::Name(trial_audio::Active())));
        canvas.Text(status,61,337,12,white,520,false,false);
        canvas.Text(message.empty()?"Changes apply immediately. Surround requires a device configured for 5.1 or 7.1.":message.c_str(),61,357,11,muted,520);
    }
    const char* labels[]={setup?"Continue":"Back","Back"};
    RowStrip(canvas,labels,nullptr,setup?2u:1u,398,focus>=count?focus-count:2u,
        [&](unsigned i){focus=count+i;},[&](unsigned i){if(ready)FrontendAction(f,setup&&i==0?unsigned(TRIAL_HF_CONTINUE):unsigned(UC_HF_BACK));});
    if(setup)FooterPrompts(canvas,{{VK_LEFT,"Change"},{VK_RIGHT,"Change"},{'F',"Continue"},{VK_RBUTTON,"Back"}});
    else if(xbox_KeyboardMode())FooterPrompts(canvas,{{VK_LEFT,"Change"},{VK_RIGHT,"Change"},{VK_RBUTTON,"Back"}});
    else FooterPrompts(canvas,{{0x103,"Navigate"},{0x101,"Change"},{0x102,"Back"}});
    ImGui::EndDisabled();EndMenu();
}

template<class T,size_t N>
void SettingChoice(MenuCanvas& c,const char* label,T& value,const T(&values)[N],const char*const(&names)[N],
                   unsigned index,unsigned& focus,int key_delta,float top=90,float step=17){
    size_t current=N;for(size_t i=0;i<N;++i)if(value==values[i])current=i;
    const int delta=SettingRow(c,label,current<N?names[current]:"Custom",index,focus,key_delta,step,top);
    if(delta)value=values[current<N?(current+N+(delta>0?1:-1))%N:delta>0?0:N-1];
}

// Sliders share the menu's row hit target and controller/key navigation.
void SettingSlider(MenuCanvas& c,const char* label,uint32_t& value,int low,int high,int increment,
                   const char* suffix,unsigned index,unsigned& focus,int key_delta,float top,float step=16,float display_scale=1,const char* display_override=nullptr){
    char text[32];std::snprintf(text,sizeof(text),"%g%s",double(value)*display_scale,trial_language::Ui(suffix));
    const int delta=SettingRow(c,label,display_override?display_override:text,index,focus,key_delta,step,top);
    const float grab_x=(ImGui::GetIO().MouseClickedPos[0].x-c.origin.x)/c.sx;
    const bool track_grab=grab_x>=410&&grab_x<=548;
    // Releasing a track drag must not also count as the row's value click.
    const int change=track_grab&&ImGui::IsMouseReleased(0)?(focus==index?key_delta:0):delta;
    if(change)value=uint32_t(std::clamp(int(value)+(change>0?increment:-increment),low,high));
    if(ImGui::IsItemActive()&&ImGui::IsMouseDown(0)&&track_grab){
        const float x=(ImGui::GetIO().MousePos.x-c.origin.x)/c.sx;
        const float raw=low+(x-418)*(high-low)/124;
        value=uint32_t(std::clamp(low+int(std::round((raw-low)/increment))*increment,low,high));
        focus=index;message.clear();
    }
    const float y=top+index*step+std::min(18.f,step)-1;
    c.Line(418,y,124,IM_COL32(118,126,121,180));
    const float knob=418+124*(float(value)-low)/(high-low);
    c.Line(knob-2,y-1,4,white);
}

void SettingsUi(const ImGuiViewport* view,bool paused){
    const bool prototype=rc_menu.panel==RollCallMenu::Graphics;
    BeginMenu("Burner graphics",view);MenuCanvas canvas(view);
    canvas.SettingsFrame(paused,reticle_page?"RETICLE":settings_pause_player<0?"GRAPHICS":settings_player?"GRAPHICS - PLAYER 2":"GRAPHICS - PLAYER 1");
    static TrialFrontendReleaseGate gate;static uint64_t epoch=0;
    static unsigned focus=0,confirmation=2;
    static float scroll=0;
    const auto generation=navigation_generation.load();
    bool reveal=epoch!=generation;
    if(epoch!=generation){epoch=generation;confirmation=2;}
    const bool ready=gate.Accept(generation,UiHeld());
    const unsigned events=frontend_events.exchange(0);
    const bool back=ready&&((events&8)||ImGui::IsMouseClicked(1,false)||ImGui::IsKeyPressed(ImGuiKey_Escape,false)||ImGui::IsKeyPressed(ImGuiKey_Q,false));
    const bool enter=TakeNativeConfirm(ready)||(ready&&(events&4));
    ImGui::BeginDisabled(!ready);
    if(reticle_page){
        const unsigned colors=prototype?2:4,backRow=colors+1;
        reticle_focus=std::min(reticle_focus,backRow);
        int delta=0;
        if(ready){
            if((events&1)||ImGui::IsKeyPressed(ImGuiKey_UpArrow))reticle_focus=(reticle_focus+backRow)%(backRow+1);
            if((events&2)||ImGui::IsKeyPressed(ImGuiKey_DownArrow)||ImGui::IsKeyPressed(ImGuiKey_Tab))reticle_focus=(reticle_focus+1)%(backRow+1);
            if((events&16)||ImGui::IsKeyPressed(ImGuiKey_LeftArrow))delta=-1;
            if((events&32)||ImGui::IsKeyPressed(ImGuiKey_RightArrow)||enter)delta=1;
        }
        const unsigned selected=reticle_focus;
        SettingSlider(canvas,"Reticle size",draft.reticle_scale,50,200,5,"%",0,reticle_focus,selected==0?delta:0,130,32);
        const char* labels[]={"Normal reticle",prototype?"Hit reticle":"Enemy reticle","Friendly NPC reticle","Pistol-spin reticle"};
        const uint32_t choices[]={0,1,2,3,4,5,6,7,8,9};
        const uint32_t original[]={0xffffff,0xff0000,0x00ff00,0x00ffff};
        for(unsigned i=0;i<colors;++i){
            SettingChoice(canvas,labels[i],draft.reticle_colors[i],choices,trial_graphics::ReticleColorNames,i+1,reticle_focus,selected==i+1?delta:0,130,32);
            const auto choice=draft.reticle_colors[i];
            const auto rgb=choice<std::size(trial_graphics::ReticlePalette)&&choice?trial_graphics::ReticlePalette[choice]:original[i];
            const auto color=IM_COL32((rgb>>16)&255,(rgb>>8)&255,rgb&255,255);
            const float y=130+(i+1)*32+8;
            canvas.Line(370,y,8,color);
            canvas.draw->AddLine(canvas.Point(374,y-4),canvas.Point(374,y+4),color,std::max(1.f,canvas.sy));
        }
        canvas.Center("Choose each reticle color. Original keeps the game's colors.",40,325,560,12,muted);
        const char* back_label[]={"Back to Graphics"};
        auto leave=[&](unsigned){reticle_page=false;frontend_events=0;++navigation_generation;};
        RowStrip(canvas,back_label,nullptr,1,395,reticle_focus==backRow?0:1,[&](unsigned){reticle_focus=backRow;},leave);
        if(back||(enter&&reticle_focus==backRow))leave(0);
        if(xbox_KeyboardMode())FooterPrompts(canvas,{{37,""},{39,"Change"},{13,"Select"},{VK_RBUTTON,"Back"}});
        else FooterPrompts(canvas,{{0x103,"Navigate"},{0x101,"Select"},{0x102,"Back"}});
        ImGui::EndDisabled();EndMenu();return;
    }else if(confirm_back){
        canvas.Center("Apply your changes?",40,163,560,24,white,true);
        canvas.Center("Save your graphics settings before going back.",50,204,540,14,white);
        const char* labels[]={"Apply","Discard","Keep editing"};
        auto activate=[&](unsigned i){
            if(i==0){if(Apply())FinishGraphics();}
            else if(i==1)FinishGraphics();
            else{confirm_back=false;++navigation_generation;frontend_events=0;}
        };
        if(ready){
            if(((events&16)||ImGui::IsKeyPressed(ImGuiKey_LeftArrow)))confirmation=(confirmation+2)%3;
            if(((events&32)||ImGui::IsKeyPressed(ImGuiKey_RightArrow))||ImGui::IsKeyPressed(ImGuiKey_Tab))confirmation=(confirmation+1)%3;
            if(enter)activate(confirmation);
        }
        RowStrip(canvas,labels,nullptr,3,257,confirmation,[&](unsigned i){confirmation=i;},activate);
    }else{
        // Keep stable row IDs and the same Apply/Discard path. The prototype
        // draws its own scene, so omit options specific to retail rendering.
        constexpr unsigned retail[]={0,1,2,5,6,7,20,3,4,9,8,21,22,10,19,13,14,15,18,12,16,17,11};
        constexpr unsigned rollCall[]={0,1,5,6,7,8,10,15,18,17};
        const unsigned* order=prototype?rollCall:retail;
        constexpr unsigned rows=std::size(retail);
        const unsigned count=prototype?std::size(rollCall):rows,total=count+3;
        // Reserve a help band inside the frame, including glyphs and shadows.
        constexpr float top=78,bottom=344,step=18,heading=22;
        const float extent=count*step+3*heading,max_scroll=std::max(0.f,extent-(bottom-top));
        const unsigned starts[]={0,prototype?5u:7u,prototype?7u:17u};
        auto position=[&](unsigned row){return unsigned(std::find(order,order+count,row)-order);};
        auto row_y=[&](unsigned row){const auto i=position(row);return top+heading+i*step+(i>=starts[1]?heading:0)+(i>=starts[2]?heading:0);};
        static bool wasPrototype=false;
        if(wasPrototype!=prototype){focus=0;scroll=0;wasPrototype=prototype;}
        focus=std::min(focus,rows+2);
        int delta=0;
        if(ready){
            int move=0;
            if((events&1)||ImGui::IsKeyPressed(ImGuiKey_UpArrow))move=-1;
            if((events&2)||ImGui::IsKeyPressed(ImGuiKey_DownArrow)||ImGui::IsKeyPressed(ImGuiKey_Tab))move=1;
            if(move){
                const unsigned current=focus<rows?position(focus):focus-rows+count;
                const unsigned next=(current+total+move)%total;
                focus=next<count?order[next]:rows+next-count;reveal=true;
            }
            if(focus<rows){
                if(((events&16)||ImGui::IsKeyPressed(ImGuiKey_LeftArrow)))delta=-1;
                if(((events&32)||ImGui::IsKeyPressed(ImGuiKey_RightArrow))||enter)delta=1;
            }else{
                if(((events&16)||ImGui::IsKeyPressed(ImGuiKey_LeftArrow)))focus=rows+(focus+2-rows)%3;
                if(((events&32)||ImGui::IsKeyPressed(ImGuiKey_RightArrow)))focus=rows+(focus+1-rows)%3;
            }
            const auto pointer=ImGui::GetIO().MousePos;
            const auto a=canvas.Point(40,top),b=canvas.Point(630,bottom);
            if(pointer.x>=a.x&&pointer.x<=b.x&&pointer.y>=a.y&&pointer.y<=b.y&&!ImGui::IsMouseDown(0))
                scroll=std::clamp(scroll-ImGui::GetIO().MouseWheel*step*3,0.f,max_scroll);
        }
        if((reveal||delta)&&focus<rows){
            const float y=row_y(focus);
            scroll=std::clamp(scroll,y+step-bottom,y-top);
            scroll=std::clamp(scroll,0.f,max_scroll);
        }
        const char* headings[]={"Display","Rendering quality","Camera and HUD"};
        for(unsigned group=0;group<3;++group){
            const float y=top+starts[group]*step+group*heading-scroll;
            if(y<top||y+heading>bottom)continue;
            canvas.Text(headings[group],61,y+3,12,white,518);
            canvas.Line(61,y+18,518,IM_COL32(118,126,121,100));
        }
        auto visible=[&](unsigned row){const float y=row_y(row)-scroll;return position(row)<count&&y>=top&&y+step<=bottom;};
        auto row_top=[&](unsigned row){return row_y(row)-scroll-row*step;};
        const unsigned keyboard_row=focus;
        auto choice=[&](const char* label,auto& value,const auto& values,const auto& names,unsigned row){
            if(visible(row))SettingChoice(canvas,label,value,values,names,row,focus,keyboard_row==row?delta:0,row_top(row),step);
        };
        auto row=[&](const char* label,const char* value,unsigned index){
            return visible(index)?SettingRow(canvas,label,value,index,focus,keyboard_row==index?delta:0,step,row_top(index)):0;
        };
        auto slider=[&](const char* label,uint32_t& value,int low,int high,int increment,const char* suffix,unsigned index){
            if(visible(index))SettingSlider(canvas,label,value,low,high,increment,suffix,index,focus,keyboard_row==index?delta:0,row_top(index),step);
        };
        const bool flags[]={false,true};const char* flag_names[]={"Off","On"};
        char resolution[48];
        if(!draft.settings.width)std::snprintf(resolution,sizeof(resolution),"Desktop");
        else std::snprintf(resolution,sizeof(resolution),"%u x %u",draft.settings.width,draft.settings.height);
        int resolution_delta=row("Resolution",resolution,0);
        if(resolution_delta&&!modes.empty()){
            size_t current=modes.size();
            for(size_t i=0;i<modes.size();++i)if(draft.settings.width==modes[i].width&&draft.settings.height==modes[i].height)current=i;
            const size_t next=current<modes.size()?(current+modes.size()+(resolution_delta>0?1:-1))%modes.size():0;
            draft.settings.width=modes[next].width;draft.settings.height=modes[next].height;
        }
        const app::DisplayMode display[]={app::DisplayMode::Fullscreen,app::DisplayMode::Borderless,app::DisplayMode::Windowed};
        const char* display_names[]={"Fullscreen","Borderless","Windowed"};
        choice("Display mode",draft.settings.display_mode,display,display_names,1);
        const uint32_t aspects[]={0,1,5,2,3,4};const char* aspect_names[]={"Automatic","4:3","16:10","16:9","21:9","32:9"};
        choice("Aspect ratio",draft.aspect,aspects,aspect_names,2);
        const uint32_t scales[]={25,50,67,75,100,125,150,200};const char* scale_names[]={"25%","50%","67%","75%","100%","125%","150%","200%"};
        choice("Internal render scale",draft.settings.render_percent,scales,scale_names,3);
        const uint32_t filters[]={0,1,2,4,8,16};const char* filter_names[]={"Game default","Off","2x","4x","8x","16x"};
        choice("Anisotropic filtering",draft.settings.aniso,filters,filter_names,4);
        choice("VSync",draft.settings.vsync,flags,flag_names,5);
        const uint32_t caps[]={30,60,90,120,144,165,240,0};const char* cap_names[]={"30","60","90","120","144","165","240","Unlimited"};
        choice("FPS limit",draft.settings.fps_cap,caps,cap_names,6);
        choice("FPS counter",draft_fps,flags,flag_names,7);
        const uint32_t fog_modes[]={0,1,2,3};const char* fog_names[]={"Off","Original","Smooth original","Distant only"};
        if(prototype){
            if(row("Distance fog",draft_fog_mode?"On":"Off",8))draft_fog_mode=draft_fog_mode?0:std::max(1u,FogMode());
        }else choice("Fog",draft_fog_mode,fog_modes,fog_names,8);
        choice("Gameplay blur",draft.gameplay_blur,flags,flag_names,21);
        choice("Frame ghosting",draft.frame_ghosting,flags,flag_names,22);
        choice("First-person body",draft.first_person_body,flags,flag_names,11);
        const uint32_t samples[]={1,2,4};const char* sample_names[]={"Off","2x","4x"};
        unsigned sample_index=draft.msaa==4?2:draft.msaa==2?1:0;
        const int sample_delta=row("MSAA",sample_names[sample_index],9);
        if(sample_delta){
            for(unsigned i=0;i<3;++i){
                sample_index=(sample_index+(sample_delta>0?1:2))%3;
                if(trial_graphics::MsaaSupported(samples[sample_index])){draft.msaa=samples[sample_index];break;}
            }
        }
        const char* lighting_names[]={"Off","Low","Medium","High","Custom"};
        const uint32_t lighting=trial_graphics::LightingPreset(draft);
        const int lighting_delta=row("Dynamic lighting",prototype?(draft.scenery?
            (draft.characters?"Full":"Scenery"):(draft.characters?"Characters":"Off")):lighting_names[lighting],10);
        if(prototype&&lighting_delta){
            unsigned receivers=unsigned(draft.scenery)*2+unsigned(draft.characters);
            receivers=(receivers+(lighting_delta>0?1:3))%4;
            draft.scenery=receivers&2;draft.characters=receivers&1;
        }else if(lighting_delta)trial_graphics::SetLightingPreset(draft,
            lighting>3?(lighting_delta>0?0:3):(lighting+(lighting_delta>0?1:3))%4);
        const uint32_t amounts[]={0,1,2};const char* amount_names[]={"Default","More","Forever"};
        choice("Ragdoll amount",draft.ragdolls,amounts,amount_names,13);
        choice("Death convulsions",draft.death_convulsions,flags,flag_names,14);
        slider("Field of view (vertical)",draft.fov,40,90,1," degrees",15);
        choice("HD HUD and menus",draft.hd_ui,flags,flag_names,16);
        if(row("Reticle settings","Edit",17)){
            reticle_page=true;reticle_focus=0;frontend_events=0;++navigation_generation;
        }
        slider("Weapon FOV",draft.weapon_fov,50,150,5,"%",18);
        choice("Iron sights",draft.iron_sights,flags,flag_names,12);
        const bool textures_available=trial_graphics::WorldTexturesAvailable();
        if(textures_available){
            choice("HD game textures",draft.world_textures,flags,flag_names,19);
        }else if(visible(19)){
            const float y=row_y(19)-scroll;ImGui::BeginDisabled();
            canvas.Hit("HD textures unavailable",50,y,540,step);
            const auto disabled=IM_COL32(111,116,112,160);
            canvas.Text("HD game textures",61,y+2,13,disabled,304);
            canvas.Text("Not installed",418,y+2,13,disabled,124);
            ImGui::EndDisabled();
        }
        const uint32_t fmv_scales[]={0,1,2};const char* fmv_names[]={"Fill","Original aspect ratio","Fill stretch"};
        choice("FMV scaling",draft.fmv_scale,fmv_scales,fmv_names,20);
        if(max_scroll>0){
        for(unsigned down=0;down<2;++down){
            const float y=down?bottom-20:top;
            const bool enabled=down?scroll<max_scroll:scroll>0;
            ImGui::BeginDisabled(!enabled);
            if(canvas.Hit(down?"graphics scroll down":"graphics scroll up",596,y,24,20))
                scroll=std::clamp(scroll+(down?step*3:-step*3),0.f,max_scroll);
            const float tip=down?y+14:y+5,base=down?y+5:y+14;
            canvas.draw->AddTriangleFilled(canvas.Point(608,tip),canvas.Point(603,base),canvas.Point(613,base),enabled?muted:disabled);
            ImGui::EndDisabled();
        }
        canvas.Rect(607,top+24,2,bottom-top-48,IM_COL32(118,126,121,70));
        const float track=bottom-top-48,thumb=track*(bottom-top)/extent;
        canvas.Rect(605,top+24+(track-thumb)*scroll/max_scroll,6,thumb,muted);
        }
        canvas.Line(60,350,520,IM_COL32(118,126,121,100));
        canvas.Text(prototype?"Graphics settings are shared with the main game.":
                    focus==11?"Show your body when looking down. Applies to both co-op players.":
                    focus==12?"Hide the reticle in iron sights. Scopes, shotguns, dual SMGs and the launcher stay unchanged.":
                    focus==22?"Previous-frame trails in gameplay and cutscenes. Shared by both co-op views.":
                    focus==21?"Scene softening when aiming or downed. Shared by both co-op views.":
                    focus==20?(draft.fmv_scale==2?"Fill stretch removes verified black borders and stretches the picture to the screen without cropping it.":draft.fmv_scale==0?"Fill removes verified black borders without stretching. Some bars may remain.":"Original aspect ratio preserves the complete movie frame, including built-in borders."):
                    focus==19?(textures_available?"Optional HD game texture pack. Keeps HUD and menus unchanged; uses more video memory.":"Not installed. Use Install HD Texture Pack in the launcher, then restart the game."):
                    focus==18?"Weapon FOV: 100% is original. Changes the gun and hands; keeps the world view.":
                    focus==17?"Change reticle size and colors for normal aim, enemies, friends and pistol spin.":
                    focus==16?"Sharper original HUD, menus, text and prompts. Keeps the original layout.":
                    focus==15?"Vertical FOV: 53 is original. Applies to gameplay; weapon zoom is preserved.":
                    focus==14?"Brief convulsions on killed enemies and downed co-op partners.":
                    focus==2?"Aspect ratio changes take effect after restarting the game.":
                    focus==3?"Render scale changes the resolution of the 3D scene.":
                    focus==8?(draft_fog_mode==0?"Removes distance fog.":
                              draft_fog_mode==1?"Uses the original game's distance fog.":
                              draft_fog_mode==2?"Keeps the original fog range with smoother colour transitions.":
                                                "A smooth far-distance fade that keeps the nearby scene clear."):
                    focus==9?"Smooths geometry edges. Higher settings increase GPU work.":
                    focus==10?(lighting==0?"World point lights off; gun, hands and flashlight stay lit.":
                               lighting==1?"Reduced character lighting; scenery point lights off.":
                               lighting==2?"Reduced scenery light range and character lighting; flashlight and effects retained.":
                               lighting==3?"Full scenery and character lighting.":
                                           "Previous custom lighting; choose a preset to replace it."):
                    focus==13?(draft.ragdolls==2?"Forever keeps bodies until mission exit; may reduce performance.":
                               "Default: 5 bodies / 30 seconds. More: 32 / 120 seconds."):
                    "Select a setting, then use the arrows to change it.",61,357,11,muted,518);
        const char* labels[]={"Apply","Discard changes","Back"};
        auto activate=[&](unsigned i){
            if(i==0)Apply();
            else if(i==1){ReadDraft();message="Changes discarded.";}
            else RequestBack();
        };
        if(enter&&focus>=rows)activate(focus-rows);
        RowStrip(canvas,labels,nullptr,3,395,focus>=rows?focus-rows:3,[&](unsigned i){focus=rows+i;},activate);
    }
    const char* status=!message.empty()?message.c_str():trial_graphics::ScalePending()?
        "Rendering quality will update on the next complete scene redraw.":Dirty()?"Changes not applied.":
        settings_pause_player<0?"":settings_player?
        "FOV and reticle colors apply to Player 2. Other graphics settings are shared.":
        "FOV and reticle colors apply to Player 1. Other graphics settings are shared.";
    canvas.Center(status,30,429,580,11,IM_COL32(207,217,219,255));
    if(xbox_KeyboardMode()){
        if(confirm_back)FooterPrompts(canvas,{{13,"Select"},{VK_RBUTTON,"Keep editing"}});
        else FooterPrompts(canvas,{{37,""},{39,"Change"},{13,"Select"},{VK_RBUTTON,"Back"}});
    }else FooterPrompts(canvas,{{0x103,"Navigate"},{0x101,"Select"},{0x102,confirm_back?"Keep editing":"Back"}});
    if(back)RequestBack();
    ImGui::EndDisabled();EndMenu();
}
#include "xbe_controls_ui.inc"
#include "xbe_language_ui.inc"
#include "xbe_cheats_ui.inc"
#include "xbe_roll_call_ui.inc"
}

void TrialFrontendPublish(const TrialFrontendFrame& frame){
    // Original profile/name/level screens suit a pad. Keep added settings and
    // desktop actions reachable in the shared main, pause and options lists.
    const bool owned_pause=trial_coop::PauseOwner()>=0&&
        ((frame.source.source_kind&0x80000000u)||(frame.source.kind==UC_HF_LIST&&frame.list_kind==3));
    const bool audio=frame.source.kind==UC_HF_LIST&&frame.list_kind==4;
    const bool options=frame.source.kind==UC_HF_LIST&&frame.list_kind==3;
    const bool native=xbox_KeyboardMode()||IsMainMenu(frame)||frame.delete_dialog||coop_open.load()||owned_pause||audio||options||frame.source.kind==TRIAL_HF_CONTROLLER;
    const bool active=TrialFrontendSupported(frame)&&native;bool changed;
    {std::lock_guard lock(context_lock);
        coop_menu.Observe(frame);
        if(coop_open&&coop_menu.phase!=trial_coop::MenuState::Choosing){coop_open=false;coop_pad_events=0;}
        changed=frontend_active.load()!=active;
        if(changed||frontend.source.epoch!=frame.source.epoch||frontend.source.owner!=frame.source.owner||
           frontend.source.screen!=frame.source.screen||frontend.source.kind!=frame.source.kind){
            frontend_action={};frontend_name_action={};frontend_events=0;++navigation_generation;
            native_confirm_generation=0;
        }
        frontend=frame;frontend_active=active;frontend_directional=active&&(audio||frame.source.kind==TRIAL_HF_CONTROLLER);
        frontend_text_entry=active&&frame.source.kind==TRIAL_HF_NAME;
        frontend_transition=native&&(frame.source.source_kind&UC_HF_TRANSITION);
        if(!native)frontend_presentation={};
        else frontend_presentation.Publish(frame,active);
    }
    if(changed)TrialGraphicsInputChanged();
}
#include "xbe_online_game_menu.h"
bool TrialFrontendTakeContinue(UcHybridFrontendAction& action){
    std::lock_guard lock(context_lock);
    if(frontend_action.kind!=TRIAL_HF_CONTINUE||!frontend_active||!TrialFrontendSupported(frontend)||frontend.list_kind!=10)return false;
    action=frontend_action;frontend_action={};return true;
}
bool TrialFrontendTakeAction(UcHybridFrontendAction& action){
    std::lock_guard lock(context_lock);if(!frontend_action.kind||(!TrialFrontendSupported(frontend)&&!TrialOnlineMenu(frontend.source)))return false;
    action=frontend_action;frontend_action={};return true;
}
bool TrialOnlineAtMainMenu(){
    std::lock_guard lock(context_lock);return frontend_active&&IsMainMenu(frontend);
}
bool TrialOnlineGameAvailable(){
    if(!trial_online_game_ready)return false;
    std::lock_guard lock(context_lock);
    if(!frontend_active||!IsMainMenu(frontend))return false;
    const auto& s=frontend.source;
    for(unsigned i=0;i<s.count;++i)if(s.rows[i].enabled&&!std::strcmp(s.rows[i].label,"NewFrontEnd-Internet-2"))return true;
    return false;
}
unsigned TrialOnlineHubActions(){
    if(!trial_online_game_ready)return 0;
    std::lock_guard lock(context_lock);
    if(!TrialOnlineHub(frontend.source)){
        const int i=TrialOnlineFriendsIndex(frontend.source);
        return i>=0&&frontend.source.rows[i].enabled?8:0;
    }
    unsigned mask=0;for(unsigned i=0;i<4;++i)if(frontend.source.rows[i].enabled)mask|=1u<<i;return mask;
}
bool TrialOnlineHubAction(unsigned index){
    if(!trial_online_game_ready||index>=4)return false;
    std::unique_lock lock(context_lock);const auto& s=frontend.source;
    if(!TrialOnlineHub(s)){
        const int friend_index=TrialOnlineFriendsIndex(s);
        if(index!=3||friend_index<0)return false;
        index=unsigned(friend_index);
    }
    if(!s.rows[index].enabled||(frontend_action.kind&&frontend_action.kind!=UC_HF_SELECT))return false;
    frontend_action={s.epoch,s.screen,s.owner,s.rows[index].row,index,UC_HF_ACTIVATE};
    frontend_events=0;native_confirm_generation=0;lock.unlock();TrialOnlineGuideSetOpen(false);return true;
}
bool TrialOnlineGameStart(){
    if(!trial_online_game_ready)return false;
    std::unique_lock lock(context_lock);
    // Resume the single existing local profile, never create or choose between saves.
    static uint64_t resumed_profile_epoch=0;
    if(TrialFrontendSupported(frontend)&&frontend.source.kind==UC_HF_PROFILES&&frontend.profile_delete_mask==1&&
       frontend.source.rows[0].enabled&&frontend.source.epoch!=resumed_profile_epoch&&!frontend_action.kind){
        const auto& p=frontend.source;resumed_profile_epoch=p.epoch;
        frontend_action={p.epoch,p.screen,p.owner,p.rows[0].row,0,UC_HF_ACTIVATE};
        return false;
    }
    if(!frontend_active||!IsMainMenu(frontend)||(frontend_action.kind&&frontend_action.kind!=UC_HF_SELECT))return false;
    const auto& s=frontend.source;
    for(unsigned i=0;i<s.count;++i){
        if(!s.rows[i].enabled||std::strcmp(s.rows[i].label,"NewFrontEnd-Internet-2"))continue;
        frontend_action={s.epoch,s.screen,s.owner,s.rows[i].row,i,UC_HF_ACTIVATE};
        frontend_events=0;native_confirm_generation=0;
        lock.unlock();TrialOnlineGuideSetOpen(false);return true;
    }
    return false;
}
bool TrialFrontendOwns(uint32_t owner,uint32_t kind){
    std::lock_guard lock(context_lock);return (frontend_active||frontend_action.kind)&&frontend.source.owner==owner&&frontend.source.kind==kind;
}
bool TrialFrontendPresents(uint32_t owner,uint32_t kind){
    std::lock_guard lock(context_lock);return frontend_presentation.Presents(owner,kind);
}
void TrialFrontendNameAction(const TrialFrontendFrame& frame,unsigned kind,const char* text){
    if(kind!=UC_HF_SELECT&&kind!=UC_HF_ACTIVATE&&kind!=UC_HF_BACK)return;
    TrialFrontendNameActionData pending{};
    if(text){size_t length=0;while(length<16&&text[length])++length;if(length>=16)return;std::memcpy(pending.text,text,length);}
    if(!TrialFrontendNameText(pending.text))return;
    std::lock_guard lock(context_lock);
    const auto& source=frame.source;
    if(!frontend_active||source.kind!=TRIAL_HF_NAME||frontend.source.kind!=TRIAL_HF_NAME||
       source.epoch!=frontend.source.epoch||source.owner!=frontend.source.owner||source.screen!=frontend.source.screen)return;
    if(frontend_name_action.identity.kind&&frontend_name_action.identity.kind!=UC_HF_SELECT)return;
    pending.identity={source.epoch,source.screen,source.owner,source.rows[0].row,0,kind};frontend_name_action=pending;
}
bool TrialFrontendTakeName(TrialFrontendNameActionData& action){
    std::lock_guard lock(context_lock);
    if(!frontend_active||frontend.source.kind!=TRIAL_HF_NAME||!frontend_name_action.identity.kind)return false;
    action=frontend_name_action;frontend_name_action={};return true;
}
static bool ControllerSupplement(){
    return !xbox_KeyboardMode()&&TrialFrontendSupported(frontend)&&
        frontend.source.kind==UC_HF_LIST&&context.owner==frontend.source.owner&&
        context.screen==frontend.source.screen&&(context.kind==2||context.kind==3);
}
void TrialFrontendPad(uint32_t buttons,uint8_t confirm,uint8_t back,int16_t x,int16_t y){
    if(TrialOnlineGuideOpen()){frontend_events=0;return;}
    const bool controls=PanelOpen()||frontend_directional.load();
    const unsigned mask=(controls?((buttons&1)||y>16000?1:0)|((buttons&2)||y<-16000?2:0)|
        ((buttons&4)||x<-16000?16:0)|((buttons&8)||x>16000?32:0):
        ((buttons&5)||x<-16000||y>16000?1:0)|((buttons&10)||x>16000||y<-16000?2:0))|
        (confirm>30?4:0)|(back>30?8:0)|((buttons&0x100)?64:0)|((buttons&0x200)?128:0);
    static uint64_t epoch=0;static unsigned previous=0;static bool released=false,panel_mode=false;
    std::lock_guard lock(context_lock);
    const bool supplement=ControllerSupplement();
    if(!frontend_active&&!supplement&&!PanelOpen()){epoch=0;released=false;previous=mask;frontend_events=0;return;}
    const bool panel=controls;
    if(epoch!=navigation_generation||panel_mode!=panel){
        epoch=navigation_generation;panel_mode=panel;released=false;previous=mask;frontend_events=0;
    }
    if(!mask)released=true;
    if(xbox_KeyboardMode()){previous=mask;frontend_events=0;return;}
    if(released)frontend_events.fetch_or((mask&~previous)&(panel?127u:255u));
    previous=mask;
}
void TrialCoopMenuPad(bool connected,uint32_t buttons,uint8_t confirm,uint8_t back,int16_t x,int16_t y,unsigned port){
    if(TrialOnlineGuideOpen()){coop_pad_events=0;return;}
    if(!coop_open){
        if(port==unsigned(trial_coop::PauseOwner()==1))TrialFrontendPad(buttons,confirm,back,x,y);
        return;
    }
    if(port>1)return;
    const unsigned mask=((buttons&5)||x<-16000||y>16000?1u:0u)|
        ((buttons&10)||x>16000||y<-16000?2u:0u)|(confirm>30?4u:0u)|(back>30?8u:0u)|(buttons&0x100?16u:0u);
    std::lock_guard lock(context_lock);
    if(!coop_open)return;
    if(connected!=coop_pad[port].connected){
        coop_menu.SetConnected(port,connected);
        coop_pad_events=0;coop_pad[1-port].released=false;
    }
    // The render thread maps these physical edges using the current selection.
    const unsigned edge=coop_pad[port].Sample(connected,mask);
    if(edge)coop_pad_events.fetch_or(edge<<(5*port));
}
void TrialFrontendObjectivesInput(bool down){
    if(TrialOnlineGuideOpen())return;
    static uint64_t generation=0;
    static bool previous=false;
    std::lock_guard lock(context_lock);
    const auto current=navigation_generation.load();
    const bool edge=down&&!previous&&generation==current;
    generation=current;previous=down;
    if(!edge||!frontend_active||PanelOpen()||quit_open||coop_open||frontend_transition||
       frontend.source.kind!=UC_HF_OBJECTIVES)return;
    const auto& s=frontend.source;
    // Same identity checks as the other native menu actions. Sampling the
    // bound action before menu filtering also supports remapped controllers.
    frontend_action={s.epoch,s.screen,s.owner,s.rows[0].row,0,UC_HF_BACK};
}
bool TrialCoopMenuOpen(){return coop_open.load();}

bool TrialControlsProfile(uint32_t* values,bool valid){
    std::lock_guard lock(context_lock);
    bool apply=valid&&profile_apply&&SameMenu(context,profile_origin)&&
        !std::memcmp(values,profile_expected,sizeof(profile_expected));
    if(apply)std::memcpy(values,profile_pending,sizeof(profile_pending));
    profile_apply=false;profile_valid=valid;
    if(valid)std::memcpy(profile_live,values,sizeof(profile_live));
    return apply;
}
void TrialGraphicsMenuContext(uint32_t manager,uint32_t screen,uint32_t owner,uint32_t kind) {
    std::lock_guard lock(context_lock);context={manager,screen,owner,kind};
}
bool TrialGraphicsOpen() { return TrialOnlineGuideOpen()||PanelOpen()||quit_open.load()||coop_open.load()||frontend_active.load(); }
bool TrialGraphicsMessage(uint32_t msg,uintptr_t key,intptr_t position) {
    if(TrialOnlineGuideOpen())return (msg>=WM_KEYFIRST&&msg<=WM_KEYLAST)||(msg>=WM_MOUSEFIRST&&msg<=WM_MOUSELAST)||msg==WM_INPUT;
    if(msg==WM_KILLFOCUS||(msg==WM_ACTIVATEAPP&&!key))native_confirm_generation=0;
    const bool owned=TrialGraphicsOpen();
    const bool confirm=key==VK_RETURN||key==VK_SPACE;
    if(owned&&confirm&&msg==WM_KEYDOWN&&!(uint64_t(position)&(1ull<<30))&&
       (key==VK_RETURN||!frontend_text_entry||PanelOpen()||quit_open)&&!trial_controls::CaptureWaiting(controls_player))
        native_confirm_generation=navigation_generation.load();
    // Transition pixels are deliberately non-interactive. Do not retain their
    // confirm taps for the original screen which will appear underneath next.
    if(frontend_transition&&confirm&&(msg==WM_KEYDOWN||msg==WM_KEYUP))return true;
    return owned&&((msg>=WM_KEYFIRST&&msg<=WM_KEYLAST)||(msg>=WM_MOUSEFIRST&&msg<=WM_MOUSELAST)||msg==WM_INPUT);
}
void TrialGraphicsFonts(const std::filesystem::path& game) {
    auto& io=ImGui::GetIO();
    // Both campaign modes share the normal main menu. Selection and readiness,
    // not availability, admit a second player at native campaign startup.
    trial_coop::SetAvailable(true);
    // Reserve model textures before the original fonts rewrite atlas pixels.
    if(trial_coop::Available())trial_coop_preview::Initialize(io.Fonts,game);
    // All TrueType faces must be registered before the retail glyph/pixel
    // rewrite. A later AddFont would invalidate and erase that custom atlas.
    rexglue_guide::ui::ConfigureFonts(io.Fonts);
    if(!TrialLoadFrontendFonts(io.Fonts,game,body_font,title_font)){
        wchar_t directory[MAX_PATH]{};
        if(GetWindowsDirectoryW(directory,MAX_PATH)){
            auto fonts=std::filesystem::path(directory)/"Fonts";
            auto body=(fonts/"arial.ttf").string(),title=(fonts/"arialbi.ttf").string();
            // Recovery fallback if the user's original font archives cannot be read.
            if(std::filesystem::exists(body))body_font=io.Fonts->AddFontFromFileTTF(body.c_str(),22);
            if(std::filesystem::exists(title))title_font=io.Fonts->AddFontFromFileTTF(title.c_str(),38);
        }
    }
    if(body_font)io.FontDefault=body_font;
    if(trial_coop::Available())trial_coop_preview::Finalize();
    rexglue_guide::ui::FinalizeGamerpics();
}
void TrialGraphicsUi() {
    TrialXrevivePopupsUi();
    TrialOnlineGuideUi();
    if(TrialOnlineGuideOpen()){
        if(roll_call::active)roll_call::music::Pause(true);
        frontend_events=0;coop_pad_events=0;native_confirm_generation=0;return;
    }
    if(xbox_KeyboardMode()&&!coop_open)frontend_events=0;
    if(!xbox_KeyboardMode())native_confirm_generation=0;
    Menu menu;TrialFrontendFrame frame;TrialFrontendPresentation presentation;bool active;
    {std::lock_guard lock(context_lock);menu=context;frame=frontend;presentation=frontend_presentation;active=frontend_active.load();}
    const bool eligible=TrialFrontendSupported(frame)&&(frame.source.kind!=UC_HF_LIST||
        (menu.owner==frame.source.owner&&menu.screen==frame.source.screen&&menu.kind==frame.list_kind));
    const bool current=active&&eligible;
    const bool graphics=eligible&&frame.source.kind==UC_HF_LIST&&frame.list_kind==3;
    const bool main=eligible&&IsMainMenu(frame);
    if(!xbox_KeyboardMode()&&!current&&eligible&&!PanelOpen()&&!quit_open&&!coop_open){
        const unsigned events=frontend_events.exchange(0);
        if(graphics&&(events&(64|128))){
            std::lock_guard lock(context_lock);
            opened=menu;settings_page=(events&128)?1:0;open_requested=true;

        }
    }
    const bool page_valid=(settings_page==3||settings_page==5)?(main&&frame.source.epoch==cheats_epoch):graphics;
    if(open_requested.load()) {
        if(page_valid&&SameMenu(menu,opened)){
            panel_open=true;open_requested=false;frontend_events=0;++navigation_generation;
            TrialGraphicsInputChanged();
            settings_pause_player=trial_coop::PauseOwner();
            settings_player=settings_pause_player<0?0u:unsigned(settings_pause_player);
            const int controls_owner=settings_pause_player>=0?settings_pause_player:(frame.source.source_kind&0x80000000u)?0:-1;
            if(settings_page==1)ControlsOpen(controls_owner);else if(settings_page==2)LanguageReadDraft();else if(settings_page==0){ReadDraft();EnumerateModes();}
            message.clear();confirm_back=false;
        }else open_requested=false;
    }
    if(panel_open&&(!page_valid||!SameMenu(menu,opened)||settings_pause_player!=trial_coop::PauseOwner()))Close();
    if(quit_open&&(!eligible||!QuitMatches(frame)||!SameMenu(menu,quit_origin)))CloseQuit();
    const bool transition=!current&&presentation.visible&&presentation.transition;
    const float skip_progress=TrialIntroProgress();
    if(skip_progress>0){
        const auto* movie_view=ImGui::GetMainViewport();
        if(movie_view->Size.x>0&&movie_view->Size.y>0){
            BeginMenu("Hold to skip movie",movie_view);MenuCanvas c(movie_view);
            c.Rect(442,422,180,44,IM_COL32(0,0,0,180));
            c.Text("HOLD TO SKIP",453,430,14,white,158,true);
            c.Rect(453,453,158,3,IM_COL32(110,118,113,140));
            c.Rect(453,453,158*skip_progress,3,white);ImGui::End();ImGui::PopStyleVar();
        }
    }
    if(trial_coop::ResourceFailure()){
        const auto* error_view=ImGui::GetMainViewport();
        if(error_view->Size.x>0&&error_view->Size.y>0){
            BeginMenu("Co-op resource warning",error_view);MenuCanvas c(error_view);
            c.Rect(20,74,600,48,IM_COL32(0,0,0,220));
            c.Center("Co-op character resources could not be loaded.",30,82,580,14,white);
            c.Center("Return to the main menu and repair the game installation.",30,103,580,11,muted);
            ImGui::End();ImGui::PopStyleVar();
        }
    }
    bool health_hud=false;
    if(trial_coop::PauseOwner()<0&&!frame.source.screen&&!(frame.source.source_kind&(0x80000000u|UC_HF_TRANSITION))&&
       !menu.kind&&!current&&!transition&&!TrialGraphicsOpen()&&!TrialIntroPlaying()){
        const unsigned presentation=trial_coop::Active()?TrialCoopPresentation():0;
        const auto* hud_view=ImGui::GetMainViewport();
        if(presentation!=2&&hud_view->Size.x>0&&hud_view->Size.y>0){
            TrialWeaponWheelUi();
            health_hud=true;
            BeginMenu("Stored health packs",hud_view,ImGuiWindowFlags_NoInputs);MenuCanvas c(hud_view,false);
            const bool split=presentation==1;
            if(!split)revive_slide[1]=0;
            for(unsigned slot=0;slot<(split?2u:1u);++slot){
                if(split){
                    DrawReviveCountdown(c,slot,TrialCoopReviveSeconds(slot));
                    const auto conversation=TrialCoopInteractionSnapshot(slot);
                    if(conversation.skip||conversation.waiting){
                        const bool controller=!trial_coop::Keyboard(slot);
                        const auto profile=trial_controls::Snapshot(controller?slot:0);
                        const unsigned source=controller?(profile.controller[0][0]?profile.controller[0][0]:profile.controller[0][1]):profile.keyboard[0][1];
                        const char* binding=controller?trial_controller::Label(source,trial_controller::FamilyFor(trial_coop::Port(slot))):xbox_KeyboardSourceName(source);
                        char label[192];
                        if(conversation.waiting)std::snprintf(label,sizeof(label),"%s",trial_language::Ui("Waiting for partner"));
                        else std::snprintf(label,sizeof(label),"[%s] %s",binding,trial_language::Ui("Skip dialogue"));
                        const float y=218.f+slot*240.f;
                        c.Rect(400,y-3,216,19,IM_COL32(0,0,0,115));
                        c.Text(label,405,y,11,white,206,false,false);
                    }
                }
                const auto status=TrialHealthPackSnapshot(slot);
                if(!trial_player_actions::HudVisible(slot)||!status.visible||!(status.opacity>0)){revive_slide[slot]=0;continue;}
                const unsigned alpha=unsigned(std::clamp(status.opacity,0.f,1.f)*255.f+.5f);
                auto faded=[&](ImU32 color){return (color&~IM_COL32_A_MASK)|(((color>>IM_COL32_A_SHIFT)*alpha/255)<<IM_COL32_A_SHIFT);};
                const bool keyboard=split?trial_coop::Keyboard(slot):xbox_KeyboardMode();
                const auto profile=trial_controls::Snapshot(keyboard?0:slot);
                const auto& bindings=profile.health_pack[keyboard?0:1];
                const unsigned source=bindings[0]?bindings[0]:bindings[1];
                const bool gesture=!keyboard&&(!source||source==14);
                const char* binding=keyboard?xbox_KeyboardSourceName(source):trial_controller::Label(source,trial_controller::FamilyFor(split?trial_coop::Port(slot):0));
                const float x=((split?74.f:106.f)+status.bar_extent)*trial_graphics::HudScale()-.5f+6.f*c.sy/c.sx;
                const float y=split?14.f+slot*240.f:38.f;
                constexpr float icon_height=16.f;
                const float icon_width=icon_height*c.sy/c.sx;
                c.Rect(x,y,icon_width,icon_height,faded(IM_COL32(38,102,49,255)));
                c.Rect(x+icon_width*.4f,y+icon_height*.2f,icon_width*.2f,icon_height*.6f,faded(IM_COL32_WHITE));
                c.Rect(x+icon_width*.2f,y+icon_height*.4f,icon_width*.6f,icon_height*.2f,faded(IM_COL32_WHITE));
                char label[192];
                std::snprintf(label,sizeof(label),"%u/%u",status.count,status.capacity);
                const auto color=faded(status.count?white:muted);
                c.Text(label,x+icon_width+3.f,y+2,12,color,0,false,false);
                DrawHealthBinding(c,keyboard,source,gesture,binding,x+icon_width+6.f+c.Width(label,12),y-1,color);
                DrawRevivePrompt(c,slot,split,status.can_revive,gesture?14:source,gesture?trial_language::Ui("Hold Down"):binding);
            }
            if(split)DrawCoopDivider(hud_view);
            ImGui::End();ImGui::PopStyleVar();
        }
    }
    if(!health_hud)revive_slide[0]=revive_slide[1]=0;
    if(!menu.kind&&!current&&!transition&&!coop_open)return;
    const auto* view=ImGui::GetMainViewport();
    if(view->Size.x<=0||view->Size.y<=0)return;
    if(coop_open)CoopUi(view);
    else if(quit_open)QuitUi(view);
    else if(panel_open){
        const bool paused=opened.kind==2||(frame.source.source_kind&0x80000000u);
        if(settings_page==1)ControlsUi(view,paused);else if(settings_page==2)LanguageUi(view,paused);else if(settings_page==3)CheatsUi(view);else if(settings_page==4)GameplayUi(view,paused);
        else if(settings_page==5&&rc_menu.panel!=RollCallMenu::Graphics)RollCallUi(view);
        else SettingsUi(view,paused||rc_menu.page==RollCallMenu::Paused);
    }
    else if(current){
        if(frame.source.kind==TRIAL_HF_CONTROLLER)ViewControlsUi(frame,view);
        else if(frame.source.kind==UC_HF_OBJECTIVES)ObjectivesUi(frame,view);
        else if(frame.delete_dialog||frame.pause_dialog)ConfirmationUi(frame,view);
        else if(frame.source.kind==UC_HF_LIST&&((frame.list_kind>=4&&frame.list_kind<=6)||frame.list_kind==10))OriginalSettingsUi(frame,view);
        else if(frame.source.kind==TRIAL_HF_NAME)NameUi(frame,view);else FrontendUi(frame,view);
    }
    else if(!xbox_KeyboardMode()&&eligible&&menu.kind==3){
        BeginMenu("PC controller shortcuts",view);MenuCanvas canvas(view);
        canvas.Rect(0,440,640,40,IM_COL32(0,0,0,255));
        FooterPrompts(canvas,{{0x104,"Graphics"},{0x105,"Controls"}});
        ImGui::End();ImGui::PopStyleVar();
    }
    else if(transition){
        // Keep only the last copied presentation while the original manager
        // fades its rows. Active identities/actions were already revoked.
        if(presentation.frame.source.kind==TRIAL_HF_CONTROLLER)ViewControlsUi(presentation.frame,view,false);
        else if(presentation.frame.source.kind==UC_HF_OBJECTIVES)ObjectivesUi(presentation.frame,view,false);
        else if(presentation.frame.delete_dialog||presentation.frame.pause_dialog)ConfirmationUi(presentation.frame,view,false);
        else if(presentation.frame.source.kind==UC_HF_LIST&&((presentation.frame.list_kind>=4&&presentation.frame.list_kind<=6)||presentation.frame.list_kind==10))OriginalSettingsUi(presentation.frame,view,false);
        else if(presentation.frame.source.kind==TRIAL_HF_NAME)NameUi(presentation.frame,view,false);
        else FrontendUi(presentation.frame,view,false);
    }
}
