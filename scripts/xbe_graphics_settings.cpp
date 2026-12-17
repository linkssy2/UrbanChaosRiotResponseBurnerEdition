#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <exception>
#include "xbe_graphics_settings.h"
#include "xbe_world_textures.h"

uint32_t TrialAspectRatio = 0;
uint32_t TrialMsaaSamples = 1;
uint32_t TrialFieldOfView = 53;
bool TrialSceneryLighting = true, TrialCharacterLighting = true;
bool TrialHdUi = false;
bool TrialWorldTextures = false;
bool TrialDeathConvulsions = true;
bool TrialGameplayBlur = true;
bool TrialFrameGhosting = true;
bool TrialFirstPersonBody = true;
bool TrialIronSights = false;
uint32_t TrialReticleScale = 100;
std::array<uint32_t,4> TrialReticleColors[2]{};
uint32_t TrialWeaponFovScale = 100;
uint32_t TrialPlayer2FieldOfView = 0, TrialPlayer2WeaponFovScale = 0;
uint32_t TrialFmvScale = 0;
uint32_t TrialCharacterQuality = 0, TrialRagdollMode = 0;
namespace trial_graphics {
static std::atomic<float> boot_aspect{16.f/9.f};
static std::atomic<uint32_t> field_of_view{53};
static std::atomic<bool> hd_ui{false};
static std::atomic<bool> world_textures{false};
static std::atomic<bool> death_convulsions{true};
static std::atomic<bool> gameplay_blur{true};
static std::atomic<bool> frame_ghosting{true};
static std::atomic<bool> first_person_body{true};
static std::atomic<bool> iron_sights{false};
static std::atomic<uint32_t> reticle_scale{100};
static std::atomic<uint32_t> reticle_colors[2][4]{};
uint32_t ReticleColor(unsigned player,unsigned state){
    return player<2&&state<4?reticle_colors[player][state].load():0;
}
static std::atomic<uint32_t> weapon_fov_scale{100};
static std::atomic<uint32_t> player2_field_of_view{53},player2_weapon_fov_scale{100};
static std::atomic<uint32_t> fmv_scale{0};
uint32_t FieldOfView(){return field_of_view.load();}
uint32_t FieldOfView(unsigned player){return player==1?player2_field_of_view.load():FieldOfView();}
bool WorldTexturesAvailable(){return uc_world_textures::Available();}
bool WorldTextures(){return world_textures.load();}
bool DeathConvulsions(){return death_convulsions.load();}
bool GameplayBlur(){return gameplay_blur.load();}
bool FrameGhosting(){return frame_ghosting.load();}
bool FirstPersonBody(){return first_person_body.load();}
bool IronSights(){return iron_sights.load();}
bool HdUi(){return hd_ui.load();}
uint32_t ReticleScale(){return reticle_scale.load();}
uint32_t WeaponFovScale(){return weapon_fov_scale.load();}
uint32_t WeaponFovScale(unsigned player){return player==1?player2_weapon_fov_scale.load():WeaponFovScale();}
uint32_t FmvScale(){return fmv_scale.load();}
static std::atomic<bool> scale_pending{false};
static std::atomic<uint32_t> msaa_samples{1},msaa_supported{2};
static std::atomic<uint32_t> effects{3};
bool SceneryLighting(){return effects.load()&1;}
bool CharacterLighting(){return effects.load()&2;}
uint32_t CharacterQuality(){return (effects.load()>>2)&1;}
uint32_t RagdollMode(){return effects.load()>>3;}
static void PublishEffects(const Draft& d){
    field_of_view=d.fov;
    hd_ui=d.hd_ui;
    world_textures=d.world_textures;
    death_convulsions=d.death_convulsions;
    gameplay_blur=d.gameplay_blur;
    frame_ghosting=d.frame_ghosting;
    first_person_body=d.first_person_body;
    iron_sights=d.iron_sights;
    reticle_scale=d.reticle_scale;
    for(unsigned p=0;p<2;++p)for(unsigned s=0;s<4;++s)reticle_colors[p][s]=TrialReticleColors[p][s];
    weapon_fov_scale=d.weapon_fov;
    player2_field_of_view=TrialPlayer2FieldOfView?TrialPlayer2FieldOfView:d.fov;
    player2_weapon_fov_scale=TrialPlayer2WeaponFovScale?TrialPlayer2WeaponFovScale:d.weapon_fov;
    fmv_scale=d.fmv_scale;
    effects=uint32_t(d.scenery)|(uint32_t(d.characters)<<1)|(d.character_quality<<2)|(d.ragdolls<<3);
}
static Draft Current(){return {app::Get(),TrialAspectRatio,TrialMsaaSamples,
    TrialSceneryLighting,TrialCharacterLighting,TrialCharacterQuality,TrialRagdollMode,TrialFieldOfView,TrialHdUi,TrialReticleScale,TrialWorldTextures,TrialWeaponFovScale,TrialFmvScale,TrialReticleColors[0],TrialDeathConvulsions,TrialGameplayBlur,TrialFrameGhosting,TrialFirstPersonBody,TrialIronSights};}
static Draft Current(unsigned player){
    Draft d=Current();
    if(player<2)d.reticle_colors=TrialReticleColors[player];
    if(player==1){d.fov=TrialPlayer2FieldOfView?TrialPlayer2FieldOfView:d.fov;
        d.weapon_fov=TrialPlayer2WeaponFovScale?TrialPlayer2WeaponFovScale:d.weapon_fov;}
    return d;
}
static void Store(const Draft& d){
    app::Get()=d.settings;TrialAspectRatio=d.aspect;TrialMsaaSamples=d.msaa;
    TrialSceneryLighting=d.scenery;TrialCharacterLighting=d.characters;
    TrialCharacterQuality=d.character_quality;TrialRagdollMode=d.ragdolls;TrialFieldOfView=d.fov;
    TrialHdUi=d.hd_ui;
    TrialWorldTextures=d.world_textures;
    TrialDeathConvulsions=d.death_convulsions;
    TrialGameplayBlur=d.gameplay_blur;
    TrialFrameGhosting=d.frame_ghosting;
    TrialFirstPersonBody=d.first_person_body;
    TrialIronSights=d.iron_sights;
    TrialReticleScale=d.reticle_scale;
    TrialReticleColors[0]=d.reticle_colors;
    TrialWeaponFovScale=d.weapon_fov;
    TrialFmvScale=d.fmv_scale;
}
uint32_t MsaaSamples(){return msaa_samples.load();}
bool MsaaSupported(uint32_t samples){return samples<32&&(msaa_supported.load()&(1u<<samples));}
void PublishMsaaSupport(uint32_t mask){
    std::lock_guard lock(app::UiLock());
    msaa_supported=mask|2u;
    if(!MsaaSupported(TrialMsaaSamples))TrialMsaaSamples=1;
    msaa_samples=TrialMsaaSamples;
}

static float RequestedAspect(const Draft& d, app::Mode desktop) {
    constexpr float ratios[]={0,4.f/3.f,16.f/9.f,21.f/9.f,32.f/9.f,16.f/10.f};
    if(d.aspect&&d.aspect<std::size(ratios))return ratios[d.aspect];
    const auto& s = d.settings;
    auto m = s.width && s.height ? app::Mode{s.width,s.height} : desktop;
    return m.height?std::clamp(float(m.width)/m.height,4.f/3.f,32.f/9.f):16.f/9.f;
}

bool Validate(const Draft& d, app::Mode desktop, std::string& message) {
    for(auto color:d.reticle_colors)if(color>=std::size(ReticlePalette)){
        message="Choose a listed reticle color.";return false;
    }
    const auto& s=d.settings;
    if(uint32_t(s.display_mode)>2 || d.aspect>5) message="Invalid display or aspect setting.";
    else if((s.width==0)!=(s.height==0) || (s.width &&
            (s.width<320 || s.height<240 || s.width>7680 || s.height>4320)))
        message="Choose Desktop or a resolution between 320 x 240 and 7680 x 4320.";
    else if(s.render_percent<25 || s.render_percent>200)
        message="Internal resolution must be between 25% and 200%.";
    else if(d.fov<40||d.fov>90)
        message="Field of view must be between 40 and 90 vertical degrees.";
    else if(d.reticle_scale<50||d.reticle_scale>200)
        message="Reticle size must be between 50% and 200%.";
    else if(d.weapon_fov<50||d.weapon_fov>150)
        message="Weapon field of view must be between 50% and 150%.";
    else if(d.fmv_scale>2)
        message="Choose Fill, Original aspect ratio or Fill stretch for FMV scaling.";
    else if(d.msaa!=1&&d.msaa!=2&&d.msaa!=4)
        message="Choose Off, 2x or 4x MSAA.";
    else if(d.character_quality>1||d.ragdolls>2)
        message="Invalid character lighting or ragdoll setting.";
    else if(s.aniso!=0 && s.aniso!=1 && s.aniso!=2 && s.aniso!=4 && s.aniso!=8 && s.aniso!=16)
        message="Choose automatic, 1x, 2x, 4x, 8x or 16x texture filtering.";
    else if(s.fps_cap && (s.fps_cap<20 || s.fps_cap>240))
        message="Choose unlimited or an FPS limit between 20 and 240.";
    else {
        auto output=s.width ? app::Mode{s.width,s.height} : desktop;
        // Guest targets can be 4:3 even while presentation is widescreen.
        uint64_t h=(uint64_t(output.height)*s.render_percent+99)/100;
        if(!output.width || !output.height || h>12288)
            message="That internal resolution exceeds the renderer's texture limit.";
        else { message.clear();return true; }
    }
    return false;
}

Draft Snapshot() {
    return Snapshot(0);
}
Draft Snapshot(unsigned player) {
    std::lock_guard lock(app::UiLock());
    return Current(player);
}

void Initialize() {
    std::lock_guard lock(app::UiLock());
    // A bad optional color must not reset valid display or camera settings.
    for(auto& colors:TrialReticleColors)for(auto& color:colors)if(color>=std::size(ReticlePalette))color=0;
    Draft d=Current();
    std::string ignored;
    if(!Validate(d,app::Desktop(),ignored)) {
        // Invalid edited files must not request huge resources during boot.
        auto join=app::Get().join_ip;
        d={};d.settings.join_ip=std::move(join);Store(d);
    }
    // A malformed or missing optional P2 value must not reset the shared
    // renderer or the existing single-player camera configuration.
    if(TrialPlayer2FieldOfView<40||TrialPlayer2FieldOfView>90)TrialPlayer2FieldOfView=d.fov;
    if(TrialPlayer2WeaponFovScale<50||TrialPlayer2WeaponFovScale>150)TrialPlayer2WeaponFovScale=d.weapon_fov;
    boot_aspect.store(RequestedAspect(d,app::Desktop()));
    msaa_samples=d.msaa;
    PublishEffects(d);
}

float AspectRatio() { return boot_aspect.load(); }
bool Widescreen() { return AspectRatio()>1.5f; }
float GameViewWidth() {
    const auto window=static_cast<HWND>(app::Window());
    RECT client{};
    if(!window||!GetClientRect(window,&client))return 0;
    const auto width=int64_t(client.right)-client.left;
    const auto height=int64_t(client.bottom)-client.top;
    if(width<=0||height<=0)return 0;
    return ViewBounds(float(width),float(height)).width;
}
bool ScalePending() { return scale_pending.load(); }
void SetScalePending(bool pending) { scale_pending.store(pending); }
bool FullscreenRequested() {
    auto s=Snapshot().settings;
    return s.display_mode==app::DisplayMode::Fullscreen && s.width && s.height;
}

static bool DisplaySupported(const app::Settings& s,std::string& message) {
    if(s.display_mode!=app::DisplayMode::Fullscreen || !s.width) return true;
    HMONITOR monitor=MonitorFromWindow(static_cast<HWND>(app::Window()),MONITOR_DEFAULTTOPRIMARY);
    MONITORINFOEXW info{};info.cbSize=sizeof(info);
    if(!GetMonitorInfoW(monitor,&info)) { message="Could not inspect the current monitor.";return false; }
    DEVMODEW mode{};mode.dmSize=sizeof(mode);
    mode.dmPelsWidth=s.width;mode.dmPelsHeight=s.height;
    mode.dmFields=DM_PELSWIDTH|DM_PELSHEIGHT;
    if(ChangeDisplaySettingsExW(info.szDevice,&mode,nullptr,CDS_TEST,nullptr)!=DISP_CHANGE_SUCCESSFUL) {
        message="This monitor does not support that fullscreen resolution. Try windowed or borderless.";
        return false;
    }
    return true;
}

bool Apply(const Draft& draft,std::string& message) {
    return Apply(draft,message,0);
}
bool Apply(const Draft& draft,std::string& message,unsigned player) {
    // Called by the renderer's UI callback, under its existing recursive lock.
    // The window receives only an asynchronous display request after saving.
    std::lock_guard lock(app::UiLock());
    if(player>1){message="Invalid player.";return false;}
    auto desktop=app::Desktop();
    if(!Validate(draft,desktop,message) || !DisplaySupported(draft.settings,message)) return false;
    if(!MsaaSupported(draft.msaa)){message="That MSAA mode is not supported by this graphics device.";return false;}
    const Draft old=Current();
    const auto old_player2_colors=TrialReticleColors[1];
    const uint32_t old_player2_fov=TrialPlayer2FieldOfView,old_player2_weapon=TrialPlayer2WeaponFovScale;
    bool display=old.settings.display_mode!=draft.settings.display_mode ||
                 old.settings.width!=draft.settings.width || old.settings.height!=draft.settings.height;
    Draft committed=draft;
    // Materialize migration before changing P1, including callers that save
    // settings before Initialize. Each player is independent from that point.
    if(TrialPlayer2FieldOfView<40||TrialPlayer2FieldOfView>90)TrialPlayer2FieldOfView=old.fov;
    if(TrialPlayer2WeaponFovScale<50||TrialPlayer2WeaponFovScale>150)TrialPlayer2WeaponFovScale=old.weapon_fov;
    if(player==1){
        TrialReticleColors[1]=draft.reticle_colors;committed.reticle_colors=old.reticle_colors;
        TrialPlayer2FieldOfView=draft.fov;TrialPlayer2WeaponFovScale=draft.weapon_fov;
        committed.fov=old.fov;committed.weapon_fov=old.weapon_fov;
    }
    Store(committed);
    app::Get().join_ip=old.settings.join_ip;
    try { app::Save(); }
    catch(const std::exception& e) {
        Store(old);
        TrialReticleColors[1]=old_player2_colors;
        TrialPlayer2FieldOfView=old_player2_fov;TrialPlayer2WeaponFovScale=old_player2_weapon;
        message=std::string("Could not save graphics settings: ")+e.what();return false;
    }
    msaa_samples=draft.msaa;
    PublishEffects(committed);
    if(display) app::ApplyDisplay();
    if(RequestedAspect(draft,desktop)!=boot_aspect.load())
        message="Changes applied and saved. Restart to update the game camera aspect.";
    else if(old.settings.render_percent!=draft.settings.render_percent || old.settings.height!=draft.settings.height||old.msaa!=draft.msaa)
        message="Changes saved. Rendering quality updates when the game redraws the scene.";
    else message="Changes applied and saved.";
    return true;
}
}
