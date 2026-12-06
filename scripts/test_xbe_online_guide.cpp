// Production transport/UI compile; service actions below use a strict fake server.
#undef NDEBUG
#define NOMINMAX
#include <windows.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <mutex>
#include "imgui.h"
static int input_changes=0;
void TrialGraphicsInputChanged(){++input_changes;}
static bool keyboard_mode=true;
int xbox_KeyboardMode(){return keyboard_mode;}
static bool picture_texture_available=true;static uint64_t last_picture_revision=0;
uint64_t TrialGuidePictureTexture(const uint8_t* pixels,size_t bytes,uint64_t revision){
    assert(pixels&&bytes==16384&&revision);last_picture_revision=revision;return picture_texture_available?42:0;
}
static bool game_available=false;static unsigned game_opened=0;
bool TrialOnlineGameAvailable(){return game_available;}
bool TrialOnlineAtMainMenu(){return game_available;}
bool TrialOnlineGameStart(){++game_opened;return true;}
static unsigned hub_actions=0,hub_selected=99;
unsigned TrialOnlineHubActions(){return hub_actions;}
bool TrialOnlineHubAction(unsigned index){hub_selected=index;return true;}
#include "xbe_online_guide_ui.inc"
#include "xbe_online_resume.h"
using namespace trial_online;
struct Server {
    unsigned calls=0,sends=0,reads=0,status=0;bool approved=false,malformed=false;
    bool wrong_title=false;unsigned invitations=0;
    std::vector<std::string> routes;
    Json operator()(const char* method,const std::string& path,const Json& body,const std::string& token){
        ++calls;routes.push_back(path);
        if(status)throw Failure(status,"Fixture failure.");
        if(path=="/api/xbl/device/start"){
            assert(token.empty()&&std::string(method)=="POST"&&body.empty());
            return {{"user_code","ABCD-1234"},{"poll_token","private-poll"},{"interval",5},{"expires_in",60}};
        }
        if(path=="/api/xbl/device/poll"){
            assert(token.empty()&&body.at("poll_token")=="private-poll");
            if(!approved)return {{"status","pending"}};
            return {{"status","approved"},{"username","Tester"},{"email","fixture@example.invalid"},{"sessionKey",malformed?"invalid\r\nheader":"private-session"}};
        }
        assert(token=="private-session");
        if(path=="/api/profile/Tester/achievements")return {{"groups",Json::array()}};
        if(path=="/api/v1/provision"){
            assert(std::string(method)=="POST"&&body.size()==7&&body.at("gamertag")=="Tester"&&body.at("email")=="fixture@example.invalid"&&body.at("virtual_network")==true);
            assert(body.at("serial_number")=="123456789012"&&body.at("mac_address")=="02:00:00:00:00:01");
            assert(body.at("hdd_key")==std::string(32,'1')&&body.at("online_key")==std::string(32,'2'));
            return {{"success",true},{"gamertag",wrong_title?"Other":"Tester"},{"email","fixture@example.invalid"},
                {"xuid","1234567890abcdef"},{"user_xuid","1234567890abcdef"},
                {"user_client_master_key",std::string(32,'3')},{"machine_account_key",std::string(32,'4')},{"guest_ip","192.168.77.2"}};
        }
        if(path=="/api/v1/xrevive/coop/invites"){
            assert(std::string(method)=="POST"&&body.size()==2&&body.at("to")=="Friend"&&body.at("titleId")=="534300F7");
            ++invitations;return Json::object();
        }
        if(path=="/api/v1/xrevive/coop/host"||path=="/api/v1/xrevive/coop/join"){
            assert(std::string(method)=="POST"&&body.at("titleId")=="534300F7"&&body.at("transport")=="xnet-v1");
            const bool host=path=="/api/v1/xrevive/coop/host";
            if(host)assert(body.size()==2);else assert(body.size()==3&&body.at("inviteId")==7);
            return {{"titleId",wrong_title?"5443000D":"534300F7"},{"transport","xnet-v1"},{"role",host?"host":"guest"},
                {"relay","relay.example.invalid:27960"},{"ticket",std::string(64,'1')},{"generation",std::string(32,'2')},
                {"xnkid",std::string(16,'3')},{"xnkey",std::string(32,'4')},{"peerXnaddr",nullptr}};
        }
        if(path=="/api/xbl/messageable-friends")return {{"friends",Json::array({{{"username","Friend"},{"displayName","Friend Display"}}})}};
        if(path=="/api/xbl/friends/requests")return {{"incoming",Json::array({{{"from","NewFriend"}}})}};
        if(path=="/api/xbl/messages/conversations")return {{"conversations",Json::array({{{"partner","Friend"},{"unread",1},{"lastBody","Hello"}}})}};
        if(path=="/api/xbl/invites")return {{"invites",Json::array({{{"from","Friend"},{"game","Urban Chaos"}}})}};
        if(path=="/api/xbl/messages/thread?with=Friend%20%26%3F")return {{"messages",Json::array({{{"from","Friend &?"},{"body","Hello"}}})}};
        if(path=="/api/xbl/messages/read"){++reads;assert(body.at("with")=="Friend &?");return Json::object();}
        if(path=="/api/xbl/messages"){++sends;assert(body.at("to")=="Friend &?"&&body.at("body")=="Hi!");return {{"created_at",1234}};}
        if(path=="/api/xbl/friends/request"){assert(body.at("to")=="NewFriend");return Json::object();}
        if(path=="/api/xbl/friends/respond"){assert(body.at("from")=="NewFriend"&&body.at("action")=="accept");return Json::object();}
        assert(false);return {};
    }
};
static void NativeSessions(){
    {
        Server service;
        Json console={{"serial_number","123456789012"},{"mac_address","02:00:00:00:00:01"},{"hdd_key",std::string(32,'1')},{"online_key",std::string(32,'2')}};
        Account a(std::ref(service),console);
        a.Execute({Action::PrepareGameAccount},0);assert(service.calls==0&&!a.GuestAccount());
        a.Execute({Action::SignIn},1);service.approved=true;a.Execute({},6);
        a.Execute({Action::PrepareGameAccount},7);assert(a.GuestAccount()&&a.GuestAccount()->user_key[0]==0x33);
        assert(a.view.notice.empty()); // Provisioning is not guest logon or gameplay success.
        service.wrong_title=true;a.Execute({Action::PrepareGameAccount},8);
        assert(!a.view.error.empty()&&a.GuestAccount()->gamertag=="Tester");
        const auto calls=service.calls;a.Execute({},9);assert(service.calls==calls);
        a.Execute({Action::SignOut},10);assert(!a.GuestAccount());
        Account missing(std::ref(service));missing.Execute({Action::SignIn},11);missing.Execute({},16);
        const auto before=service.calls;missing.Execute({Action::PrepareGameAccount},17);
        assert(service.calls==before&&!missing.GuestAccount()&&!missing.view.error.empty());
    }
    Server server;Account account(std::ref(server));
    account.Execute({Action::HostSession},0);assert(!account.Session()&&server.calls==0);
    account.Execute({Action::SignIn},1);server.approved=true;account.Execute({},6);
    account.Execute({Action::InviteSession,"Friend"},6);assert(server.invitations==0);
    account.Execute({Action::HostSession},7);
    assert(account.Session()&&account.Session()->role=="host"&&account.view.session_created);
    // Session creation alone never claims a gameplay/relay connection.
    assert(account.view.notice.empty());
    account.Execute({Action::InviteSession,"Stranger"},7);assert(server.invitations==0);
    account.Execute({Action::InviteSession,"Friend"},7);assert(server.invitations==1&&account.view.notice=="Invitation sent.");
    server.status=503;account.Execute({Action::InviteSession,"Friend"},7);assert(server.invitations==1&&!account.view.error.empty());
    server.status=0;account.Execute({},7);assert(server.invitations==1); // Never retry a failed write automatically.
    unsigned calls=server.calls;
    for(const char* bad:{"", "-1", "4294967296", "0", "7/other", "Friend"}){
        account.Execute({Action::JoinSession,bad},8);assert(server.calls==calls&&account.Session()->role=="host");
    }
    account.Execute({Action::JoinSession,"7"},9);assert(account.Session()->role=="guest");
    account.Execute({Action::InviteSession,"Friend"},9);assert(server.invitations==1);
    server.wrong_title=true;account.Execute({Action::HostSession},10);
    assert(!account.Session()&&!account.view.session_created&&!account.view.error.empty());
    server.wrong_title=false;account.Execute({Action::HostSession},11);assert(account.Session());
    server.status=503;account.Execute({Action::HostSession},12);assert(!account.Session()&&!account.view.session_created);
    server.status=0;account.Execute({Action::HostSession},13);assert(account.Session());
    account.Execute({Action::SignOut},14);assert(!account.Session()&&!account.view.session_created);
    for(const auto& route:{"/api/v1/xrevive/coop/host", "/api/v1/xrevive/coop/join", "/api/v1/xrevive/coop/invites"}){
        bool rejected=false;try{Http("GET",route,Json::object(),"fixture");}catch(const Failure&){rejected=true;}assert(rejected);
        rejected=false;try{Http("POST",route,Json::object(),"");}catch(const Failure&){rejected=true;}assert(rejected);
    }
    const auto rows=Rows({{"invites",Json::array({{{"inviteId",7},{"titleId","534300F7"},{"hostGamertag","Friend"},{"gameName","Urban Chaos"}}})}},"invites","from","game");
    assert(rows.size()==1&&rows[0].invite_id==7&&rows[0].title_id=="534300F7"&&rows[0].user=="Friend");
    bool rejected=false;try{Rows({{"invites",Json::array({{{"inviteId",-1}}})}},"invites","from","game");}catch(const Failure&){rejected=true;}assert(rejected);
}
struct PictureFixtureDirectory {
    std::filesystem::path root=std::filesystem::temp_directory_path()/
        ("ucrr-guide-picture-test-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    PictureFixtureDirectory(){assert(std::filesystem::create_directory(root));}
    ~PictureFixtureDirectory(){
        for(const auto& entry:std::filesystem::directory_iterator(root)){if(entry.is_directory()){for(const auto& image:std::filesystem::directory_iterator(entry.path())){assert(image.is_regular_file());std::filesystem::remove(image.path());}}
            std::filesystem::remove(entry.path());}
        std::filesystem::remove(root);
    }
};
static void PicturePersistence(){
    PictureFixtureDirectory fixture;const auto path=fixture.root/"pictures.json";Gamerpics pics(path);
    assert(pics.Get("")==-1&&!std::filesystem::exists(path));
    assert(pics.Set("",0)&&pics.Set("Tester",8)&&pics.Set("Other",3));
    assert(pics.Get("")==0&&pics.Get("tEsTeR")==8&&pics.Get("Other")==3&&pics.Get("Unselected")==-1);
    auto bytes=[&]{std::ifstream f(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});};
    auto write=[&](const std::string& text){std::ofstream f(path,std::ios::binary);f<<text;f.close();assert(f);};
    const auto valid=bytes();
    for(int invalid:{-1,9,2147483647})assert(!pics.Set("Tester",invalid)&&bytes()==valid);
    for(const auto& invalid:{std::string("{} trailing"),std::string("{\"tester\":4294967296}"),std::string("{\"tester\":9}"),std::string(16385,' ')}){
        write(invalid);assert(pics.Get("Tester")==-1&&!pics.Set("Tester",1)&&bytes()==invalid);
    }
    write(valid);const auto alias=fixture.root/"alias.json";std::filesystem::create_hard_link(path,alias);
    assert(!pics.Set("Tester",2)&&bytes()==valid);std::filesystem::remove(alias);
    assert(SetFileAttributesW(path.c_str(),FILE_ATTRIBUTE_READONLY));
    assert(!pics.Set("Tester",2)&&bytes()==valid);assert(SetFileAttributesW(path.c_str(),FILE_ATTRIBUTE_NORMAL));
    assert(Gamerpics(path).Get("Tester")==8); // persisted across a fresh reader
    assert(!pics.Set(std::string(129,'x'),1)&&!pics.Set("bad\nprofile",1)&&bytes()==valid);
    Json full=Json::object();for(int i=0;i<64;++i)full["profile"+std::to_string(i)]=i%9;
    write(full.dump());assert(pics.Set("profile0",8));const auto limit=bytes();
    assert(!pics.Set("overflow",1)&&bytes()==limit);write(valid);
    assert(std::distance(std::filesystem::directory_iterator(fixture.root),std::filesystem::directory_iterator{})==1);
    std::vector<uint8_t> image(Gamerpics::kBytes);for(size_t i=0;i<image.size();++i)image[i]=uint8_t(i%251);
    std::vector<uint8_t> reloaded{17};assert(!pics.SetCustom("Tester",std::span(image).first(2))&&bytes()==valid);
    assert(pics.SetCustom("Tester",image)&&pics.Get("Tester")==9&&Gamerpics(path).Custom("TESTER",reloaded)&&reloaded==image);
    assert(pics.Get("Other")==3);assert(pics.SetCustom("Other",image));
    const auto custom=bytes();const auto settings=Json::parse(custom);auto directory=path;directory+=".images";
    const auto saved=directory/settings["tester"]["custom"].get<std::string>();
    {std::ofstream f(saved,std::ios::binary);f<<"bad";}reloaded={17};assert(!pics.Custom("Tester",reloaded)&&reloaded==std::vector<uint8_t>{17});
    assert(pics.SetCustom("Tester",image)&&pics.Custom("Other",reloaded));assert(!std::filesystem::exists(saved));
    assert(pics.Set("Tester",2)&&pics.Get("Tester")==2&&pics.Custom("Other",reloaded));
    assert(std::distance(std::filesystem::directory_iterator(directory),std::filesystem::directory_iterator{})==1);
    assert(pics.Set("Other",3));assert(std::filesystem::is_empty(directory));
}
static void PictureImageDecode(){
    PictureFixtureDirectory fixture;const auto bmp=fixture.root/"landscape.bmp";
    auto write_bmp=[&](unsigned width,unsigned height){
        const unsigned pitch=(width*3+3)&~3u;std::vector<uint8_t> bytes(54+size_t(pitch)*height);
        auto u32=[&](unsigned at,unsigned value){for(unsigned i=0;i<4;++i)bytes[at+i]=uint8_t(value>>(8*i));};
        bytes[0]='B';bytes[1]='M';u32(2,unsigned(bytes.size()));u32(10,54);u32(14,40);u32(18,width);u32(22,height);
        bytes[26]=1;bytes[28]=24;u32(34,pitch*height);
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){auto* pixel=bytes.data()+54+size_t(y)*pitch+x*3;
            pixel[x<width/4?2:x>=width*3/4?0:1]=255;}
        std::ofstream f(bmp,std::ios::binary);f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());f.close();assert(f);
    };
    write_bmp(128,64);std::vector<uint8_t> pixels{19};assert(LoadGamerpicImage(bmp,pixels)&&pixels.size()==Gamerpics::kBytes);
    for(size_t i=0;i<pixels.size();i+=4)assert(pixels[i]==0&&pixels[i+1]==255&&pixels[i+2]==0&&pixels[i+3]==255);
    // Exercise supported PNG/JPEG decoders with WIC's own encoders, including source alpha.
    const HRESULT apartment=CoInitializeEx(nullptr,COINIT_MULTITHREADED);assert(SUCCEEDED(apartment));
    for(bool jpeg:{false,true}){
        using Microsoft::WRL::ComPtr;ComPtr<IWICImagingFactory> factory;ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;ComPtr<IWICBitmapFrameEncode> frame;ComPtr<IPropertyBag2> properties;
        const auto path=fixture.root/(jpeg?"source.jpg":"source.png");
        assert(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))));
        assert(SUCCEEDED(factory->CreateStream(&stream))&&SUCCEEDED(stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE)));
        assert(SUCCEEDED(factory->CreateEncoder(jpeg?GUID_ContainerFormatJpeg:GUID_ContainerFormatPng,nullptr,&encoder)));
        assert(SUCCEEDED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache))&&SUCCEEDED(encoder->CreateNewFrame(&frame,&properties)));
        assert(SUCCEEDED(frame->Initialize(properties.Get()))&&SUCCEEDED(frame->SetSize(64,64)));
        auto format=jpeg?GUID_WICPixelFormat24bppBGR:GUID_WICPixelFormat32bppBGRA;assert(SUCCEEDED(frame->SetPixelFormat(&format)));
        const unsigned channels=jpeg?3:4;std::vector<uint8_t> source(64*64*channels);
        for(size_t i=0;i<source.size();i+=channels){source[i+1]=255;if(!jpeg)source[i+3]=128;}
        assert(SUCCEEDED(frame->WritePixels(64,64*channels,UINT(source.size()),source.data()))&&SUCCEEDED(frame->Commit())&&SUCCEEDED(encoder->Commit()));
        frame.Reset();encoder.Reset();stream.Reset();assert(LoadGamerpicImage(path,pixels));
        for(size_t i=0;i<pixels.size();i+=4)assert(pixels[i]<3&&pixels[i+1]>250&&pixels[i+2]<3&&pixels[i+3]==(jpeg?255:128));
    }
    CoUninitialize();
    write_bmp(4097,1);pixels={19};assert(!LoadGamerpicImage(bmp,pixels)&&pixels==std::vector<uint8_t>{19});
    {std::ofstream f(bmp,std::ios::binary);f<<"not an image";}assert(!LoadGamerpicImage(bmp,pixels)&&pixels==std::vector<uint8_t>{19});
    {std::ofstream f(bmp,std::ios::binary);f.seekp(16*1024*1024);f.put('x');}assert(!LoadGamerpicImage(bmp,pixels)&&pixels==std::vector<uint8_t>{19});
}
static void Protocol(){
    assert(Encode("A &?/#") == "A%20%26%3F%2F%23");
    assert(!HeaderToken("x\r\ny")&&HeaderToken("abc-_=123"));
    assert(MessageValid(std::string(320,'a'))&&!MessageValid(std::string(321,'a'))&&!MessageValid(" \n\t"));
    std::string emoji;for(int i=0;i<160;++i)emoji+="\xf0\x9f\x94\xa5";
    assert(MessageValid(emoji)&&!MessageValid(emoji+"a")&&!MessageValid("\xc0\x80")&&!MessageValid("\xed\xa0\x80"));
    Server server;Account a(std::ref(server));
    a.Execute({Action::SignIn},0);assert(a.Pending()&&a.view.code=="ABCD-1234"&&server.calls==1);
    a.Execute({},4);assert(server.calls==1);a.Execute({},5);assert(server.calls==2&&a.Pending());
    server.approved=true;a.Execute({},10);assert(a.Pending()&&!a.view.pending&&a.view.username=="Tester"&&a.view.code.empty());
    assert(a.view.friends.size()==1&&a.view.requests.size()==1&&a.view.conversations[0].unread&&a.view.invites.size()==1);
    a.Execute({Action::Thread,"Friend &?"},11);assert(a.view.messages.size()==1&&server.reads==1);
    a.Execute({Action::Send,"Friend &?","Hi!"},12);assert(server.sends==1&&a.view.sent==1);
    a.Execute({Action::AddFriend,"NewFriend"},13);a.Execute({Action::Accept,"NewFriend"},14);assert(a.view.requests.empty());
    server.status=503;a.Execute({Action::Refresh},15);assert(a.view.username=="Tester"&&a.view.friends.size()==1&&!a.view.error.empty());
    a.Execute({Action::Send,"Friend &?","Hi!"},16);assert(a.view.sent==1);const auto calls=server.calls;
    a.Execute({},99);assert(server.calls==calls+1&&server.sends==1&&server.routes.back()=="/api/profile/Tester/achievements"); // Poll reads, never retry an ambiguous write.
    server.status=401;a.Execute({Action::Refresh},100);assert(a.view.username.empty()&&a.view.friends.empty()&&!a.view.error.empty());
    server.status=0;server.approved=false;a.Execute({Action::SignIn},110);a.Execute({},170);assert(!a.Pending()&&a.view.code.empty());
    a.Execute({Action::SignIn},180);a.Execute({Action::SignOut},181);a.Execute({},190);assert(!a.Pending()&&a.view.username.empty());
    server.approved=server.malformed=true;a.Execute({Action::SignIn},200);a.Execute({},205);assert(a.view.username.empty()&&!a.view.error.empty());
    bool rejected=false;try{Rows(Json{{"friends","wrong"}},"friends","username","displayName");}catch(const Failure&){rejected=true;}assert(rejected);
}
static void HotkeysAndUi(){
    assert(!TrialOnlineGuideOpen());
    assert(TrialOnlineGuideHotkey(WM_KEYDOWN,VK_F10,0)&&TrialOnlineGuideOpen()&&input_changes==1);
    assert(TrialOnlineGuideHotkey(WM_KEYDOWN,VK_F10,1ll<<30)&&TrialOnlineGuideOpen());
    assert(!TrialOnlineGuideHotkey(WM_SYSKEYDOWN,VK_F4,1ll<<29));
    ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;
    io.DisplaySize={1280,720};io.DeltaTime=1.f/60;rexglue_guide::ui::ConfigureFonts(io.Fonts);io.Fonts->Build();assert(rexglue_guide::ui::FinalizeGamerpics());
    for(int i=0;i<3;++i){ImGui::NewFrame();TrialOnlineGuideUi();ImGui::Render();}
    assert(ImGui::GetDrawData()->TotalVtxCount>0);
    assert(TrialOnlineGuideHotkey(WM_KEYDOWN,VK_ESCAPE,0)&&trial_online_guide_back);
    ImGui::NewFrame();TrialOnlineGuideUi();ImGui::Render();
    assert(!TrialOnlineGuideOpen()&&input_changes==2);
    ImGui::DestroyContext();
}
static void CancelInFlight(){
    std::mutex m;std::condition_variable cv;bool started=false,release=false;
    Server server;
    Client client([&](const char* method,const std::string& route,const Json& body,const std::string& token){
        {std::unique_lock lock(m);started=true;cv.notify_one();cv.wait(lock,[&]{return release;});}
        return server(method,route,body,token);
    });
    assert(client.Submit({Action::SignIn}));
    {std::unique_lock lock(m);assert(cv.wait_for(lock,std::chrono::seconds(2),[&]{return started;}));}
    assert(client.Submit({Action::SignOut}));
    {std::lock_guard lock(m);release=true;cv.notify_one();}
    for(int i=0;i<100&&client.Snapshot().busy;++i)std::this_thread::sleep_for(std::chrono::milliseconds(10));
    const auto state=client.Snapshot();assert(!state.busy&&!state.pending&&state.code.empty()&&state.username.empty());
}
namespace rexglue_guide {
struct GuideFixture {
    static void AchievementPopups(){
        ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize={1280,720};io.DeltaTime=1.f/60;
        ui::ConfigureFonts(io.Fonts);io.Fonts->Build();assert(ui::FinalizeGamerpics());
        GuideDialog guide;View state;state.username="Tester";
        auto frame=[&]{ImGui::NewFrame();guide.Notifications(state);ImGui::Render();};
        frame();assert(guide.toasts_.empty());
        Achievement a;a.id=2;a.name="New unlock";a.group="Urban Chaos";a.description="New progress";a.points=10;a.earned=true;
        state.achievement_revision=1;state.achievements={a};state.achievement_unlocks={{1,a}};
        frame();assert(guide.toasts_.size()==1&&ImGui::GetDrawData()->TotalVtxCount>0);
        frame();assert(guide.toasts_.size()==1);
        float x,y;{std::lock_guard lock(trial_online_toast_mutex);assert(trial_online_toast_visible);x=(trial_online_toast_bounds[0]+trial_online_toast_bounds[2])/2;y=(trial_online_toast_bounds[1]+trial_online_toast_bounds[3])/2;}
        TrialOnlineGuideSetOpen(false);
        const intptr_t point=(int(y)<<16)|int(x);
        assert(TrialOnlineGuideHotkey(WM_LBUTTONDOWN,0,point)&&TrialOnlineGuideOpen());
        assert(TrialOnlineGuideHotkey(WM_LBUTTONUP,0,point));
        frame();assert(guide.Current().kind==PageKind::kAchievements);
        guide.state_=state;guide.submit_=[](Command){return true;};guide.BuildRows();
        assert(guide.list_.rows.back().label=="New unlock");
        TrialOnlineGuideSetOpen(false);
        assert(TrialOnlineGuideHotkey(WM_KEYDOWN,VK_F10,0));frame();assert(guide.Current().kind==PageKind::kAchievements);
        state={};frame();assert(guide.toasts_.empty()&&!trial_online_toast_visible);
        TrialOnlineGuideSetOpen(false);ImGui::DestroyContext();
    }
    static void Pictures(){
        PictureFixtureDirectory fixture;const auto path=fixture.root/"pictures.json";
        ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.DisplaySize={1280,720};io.DeltaTime=1.f/60;
        io.BackendFlags|=ImGuiBackendFlags_HasGamepad;
        ui::ConfigureFonts(io.Fonts);io.Fonts->Build();assert(ui::FinalizeGamerpics());
        unsigned char* pixels=nullptr;int atlas_width=0,atlas_height=0;io.Fonts->GetTexDataAsRGBA32(&pixels,&atlas_width,&atlas_height);
        for(int i=0;i<9;++i){const auto* rect=io.Fonts->GetCustomRectByIndex(ui::picture_rects[i]);
            for(int y=0;y<64;++y)assert(!std::memcmp(pixels+(size_t(rect->Y+y)*atlas_width+rect->X)*4,gamerpics[i]+y*256,256));}
        ImGui::NewFrame();auto* circle=ImGui::GetBackgroundDrawList();
        for(int index=-1;index<9;++index){const int first=circle->VtxBuffer.Size;
            if(index<0)ui::CircleImage(circle,ImTextureID(42),{100,100},{160,160},{0,0},{1,1},1);
            else assert(ui::Gamerpic(circle,index,{100,100},{160,160},1,true));
            assert(circle->VtxBuffer.Size>first+40);
            for(int i=first;i<circle->VtxBuffer.Size;++i){const auto& v=circle->VtxBuffer[i];
                assert(std::hypot(v.pos.x-130,v.pos.y-130)<=30.6f&&v.uv.x>=0&&v.uv.x<=1&&v.uv.y>=0&&v.uv.y<=1);}
        }ImGui::Render();
        GuideDialog guide;guide.pictures_=Gamerpics(path);trial_online::View state;unsigned requests=0;
        auto frame=[&]{ImGui::NewFrame();guide.Frame(state,[&](trial_online::Command){++requests;return true;});ImGui::Render();};
        auto key=[&](ImGuiKey key){io.AddKeyEvent(key,true);frame();io.AddKeyEvent(key,false);frame();};
        frame();assert(guide.picture_==-1&&!std::filesystem::exists(path)&&!guide.pad_);
        keyboard_mode=false;frame();assert(guide.pad_);
        key(ImGuiKey_GamepadL1);assert(guide.blade_==1);
        key(ImGuiKey_GamepadR1);assert(guide.blade_==2);
        keyboard_mode=true;frame();assert(!guide.pad_);
        key(ImGuiKey_Q);assert(guide.blade_==1);key(ImGuiKey_E);assert(guide.blade_==2);
        guide.OpenPictures();frame();assert(guide.list_.row_hits.size()==10);
        key(ImGuiKey_RightArrow);assert(guide.Current().selected==1);
        key(ImGuiKey_GamepadDpadDown);assert(guide.Current().selected==4);
        key(ImGuiKey_Enter);assert(guide.Current().kind==PageKind::kHome&&guide.picture_==4&&Gamerpics(path).Get("")==4);
        guide.OpenPictures();frame();key(ImGuiKey_LeftArrow);key(ImGuiKey_GamepadFaceRight);
        assert(guide.Current().kind==PageKind::kHome&&guide.picture_==4&&Gamerpics(path).Get("")==4);
        state.username="Tester";frame();assert(guide.picture_==-1);guide.OpenPictures();frame();
        const auto hit=guide.list_.row_hits[8];io.AddMousePosEvent((hit.first.x+hit.second.x)*.5f,(hit.first.y+hit.second.y)*.5f);frame();
        io.AddMouseButtonEvent(0,true);frame();io.AddMouseButtonEvent(0,false);frame();
        assert(guide.picture_==8&&Gamerpics(path).Get("Tester")==8&&Gamerpics(path).Get("")==4);
        io.AddMousePosEvent(-10000,-10000);frame();guide.OpenPictures();frame();
        assert(SetFileAttributesW(path.c_str(),FILE_ATTRIBUTE_READONLY));
        guide.Current().selected=2;key(ImGuiKey_GamepadFaceDown);
        assert(guide.Current().kind==PageKind::kGamerpics&&guide.picture_==8&&!guide.picture_error_.empty());
        assert(SetFileAttributesW(path.c_str(),FILE_ATTRIBUTE_NORMAL));key(ImGuiKey_GamepadFaceDown);
        assert(guide.Current().kind==PageKind::kHome&&guide.picture_==2&&Gamerpics(path).Get("Tester")==2);
        state.username="Other";frame();assert(guide.picture_==-1);
        state.username="Tester";frame();assert(guide.picture_==2);
        for(const auto size:{ImVec2(640,480),ImVec2(1280,720),ImVec2(1920,1080),ImVec2(2560,1080)}){
            io.DisplaySize=size;guide.OpenPictures();frame();assert(guide.list_.row_hits.size()==10);
            for(const auto& rect:guide.list_.row_hits)assert(rect.first.x>=0&&rect.first.y>=0&&rect.second.x<=size.x&&rect.second.y<=size.y&&rect.second.x>rect.first.x);
            assert(ImGui::GetDrawData()->TotalVtxCount>0);guide.Back();
        }
        guide.OpenPictures();frame();guide.Current().selected=8;key(ImGuiKey_GamepadDpadDown);assert(guide.Current().selected==9);
        key(ImGuiKey_UpArrow);assert(guide.Current().selected==6&&guide.list_.rows[9].label=="Choose custom...");
        std::vector<uint8_t> custom(Gamerpics::kBytes,175);guide.picture_import_=std::make_shared<GuideDialog::PictureImport>();
        guide.picture_import_->pixels=custom;guide.picture_import_->loaded=true;guide.picture_import_->done=true;frame();
        assert(guide.picture_==9&&guide.Current().kind==PageKind::kHome&&last_picture_revision==guide.picture_revision_);
        const auto revision=guide.picture_revision_;state.username="Other";frame();assert(guide.picture_==-1);
        state.username="Tester";frame();assert(guide.picture_==9&&guide.custom_picture_==custom&&guide.picture_revision_>revision);
        picture_texture_available=false;frame();assert(guide.picture_==9&&guide.custom_picture_==custom);picture_texture_available=true;
        guide.OpenPictures();frame();assert(SetFileAttributesW(path.c_str(),FILE_ATTRIBUTE_READONLY));
        guide.ApplyCustomPicture(std::vector<uint8_t>(Gamerpics::kBytes,32));frame();
        assert(guide.picture_==9&&guide.custom_picture_==custom&&!guide.picture_error_.empty());
        assert(SetFileAttributesW(path.c_str(),FILE_ATTRIBUTE_NORMAL));guide.Back();
        assert(requests==0);ImGui::DestroyContext();
    }
    static void Run(){
        ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;
        io.DisplaySize={1280,720};io.DeltaTime=1.f/60;ui::ConfigureFonts(io.Fonts);io.Fonts->Build();assert(rexglue_guide::ui::FinalizeGamerpics());
        GuideDialog guide;trial_online::View state;std::vector<trial_online::Command> commands;
        auto frame=[&]{ImGui::NewFrame();guide.Frame(state,[&](trial_online::Command command){commands.push_back(command);return true;});ImGui::Render();};
        frame();assert(guide.blade_hits_.size()==3&&guide.list_.rows.size()==6);
        game_available=true;frame();assert(guide.list_.rows[0].label=="Open Xbox Live");
        guide.list_.rows[0].activate();assert(game_opened==1&&commands.empty());game_available=false;frame();
        hub_actions=15;frame();
        assert(guide.list_.rows[0].label=="Create Xbox Live game");guide.list_.rows[0].activate();assert(hub_selected==2);
        assert(guide.list_.rows[1].label=="Find Xbox Live game");guide.list_.rows[1].activate();assert(hub_selected==1);
        assert(guide.list_.rows[3].label=="Xbox Live friends and invitations");guide.list_.rows[3].activate();assert(hub_selected==3&&commands.empty());
        hub_actions=0;frame();
        guide.list_.rows[0].activate();frame();assert(guide.screen_==Screen::kSignIn);
        assert(guide.list_.rows[1].label=="Create an account");
        guide.list_.rows[0].activate();assert(commands.back().action==Action::SignIn);
        state.pending=true;state.code="FIXTURE-CODE";frame();assert(guide.list_.rows[0].label==state.code);
        guide.list_.rows[2].activate();assert(commands.back().action==Action::SignOut);
        state={};state.username="Tester";state.friends={{"Friend","Friend name"}};state.requests={{"Request",""}};state.conversations={{"Friend","Hello"}};state.invites={{"Friend","Urban Chaos"}};
        frame();assert(guide.screen_==Screen::kGuide&&guide.blade_==2);
        guide.Switch(-2);frame();assert(guide.Current().kind==PageKind::kFriends&&guide.list_.rows.back().label=="Friend");
        guide.list_.rows.back().activate();frame();assert(commands.back().action==Action::Thread&&commands.back().user=="Friend");
        assert(guide.Current().kind==PageKind::kConversation);
        guide.EnterText("Message to ",3,"Friend");std::memcpy(guide.entry_->value,"Keep my draft",14);
        state.error="Connection failed";frame();assert(guide.entry_&&std::string(guide.entry_->value)=="Keep my draft");
        state.error.clear();++state.sent;frame();assert(!guide.entry_);
        guide.Back();assert(guide.Current().kind==PageKind::kFriends);
        for(const auto size:{ImVec2(640,480),ImVec2(1280,720),ImVec2(1920,1080),ImVec2(2560,1080)}){
            io.DisplaySize=size;
            for(int blade=0;blade<4;++blade){guide.blade_=blade;frame();assert(ImGui::GetDrawData()->TotalVtxCount>0&&guide.blade_hits_.size()==3);}
        }
        // Switching data invalidates the old mouse row targets before another action.
        guide.blade_=0;frame();state.friends={{"DifferentFriend",""}};guide.state_=state;guide.BuildRows();assert(guide.list_.row_hits.empty());
        ImGui::DestroyContext();
    }
};
}


static void AchievementService(){
    Server server;server.approved=true;
    Json payload={{"groups",Json::array({{{"displayName","Urban Chaos"},{"achievements",Json::array({
        {{"id",1},{"name","Already earned"},{"description","Earlier progress"},{"points",5},{"earned",true}},
        {{"id",2},{"name","New unlock"},{"description","New progress"},{"points",10},{"earned",false}}
    })}}})}};
    bool unavailable=false;
    Account account([&](const char* method,const std::string& path,const Json& body,const std::string& token){
        if(path=="/api/profile/Tester/achievements"){
            assert(std::string(method)=="GET"&&token=="private-session"&&body.empty());
            if(unavailable)throw Failure(503,"offline");return payload;
        }return server(method,path,body,token);
    });
    account.Execute({Action::SignIn},1);account.Execute({},6);
    assert(account.view.achievements.size()==2&&account.view.achievement_unlocks.empty());
    payload["groups"][0]["achievements"][1]["earned"]=true;
    account.Execute({},35);assert(account.view.achievement_unlocks.empty());
    account.Execute({},36);assert(account.view.achievement_unlocks.size()==1&&account.view.achievement_revision==1);
    account.Execute({Action::Achievements},37);assert(account.view.achievement_unlocks.size()==1);
    unavailable=true;account.Execute({Action::Achievements},38);
    assert(account.view.achievements.size()==2&&!account.view.achievement_error.empty());
    unavailable=false;payload["groups"][0]["achievements"][1]["id"]=1;
    account.Execute({Action::Achievements},39);assert(!account.view.achievement_error.empty()&&account.view.achievement_revision==1);
    account.Execute({Action::SignOut},40);assert(account.view.achievements.empty()&&account.view.achievement_unlocks.empty());
}

static void RestartAccountSelection(){
    using trial_online::ResumeAccount;
    std::vector<uint8_t> memory(0x30000);auto* base=memory.data();
    auto word=[&](uint32_t p,uint32_t n){std::memcpy(base+p,&n,4);};
    word(0x10000,0x48A54C);word(0x20000,0x48F740);word(0x10014,1);
    word(0x10028,1);word(0x10044,0x21000);word(0x10048,0x21038);
    word(0x21018,15);std::strcpy((char*)base+0x21004,"Tester");
    ResumeAccount disabled(nullptr,"Tester");assert(!disabled.Accept(base,0x10000,0x20000));
    ResumeAccount match("1","tester");
    word(0x10024,1);assert(!match.Accept(base,0x10000,0x20000));word(0x10024,0);
    word(0x10014,2);assert(!match.Accept(base,0x10000,0x20000));word(0x10014,1);
    word(0x10048,0x21039);assert(!match.Accept(base,0x10000,0x20000));word(0x10048,0x21038);
    assert(!match.Accept(base,0x11000,0x20000));
    ResumeAccount wrong("1","Another");assert(!wrong.Accept(base,0x10000,0x20000));
    assert(match.Accept(base,0x10000,0x20000)&&!match.Accept(base,0x10000,0x20000));
    memory.resize(0x8002000);base=memory.data();word(0x21018,16);word(0x21004,0x8001000);
    std::strcpy((char*)base+0x8001000,"Tester");ResumeAccount high("1","Tester");
    assert(!high.Accept(base,0x10000,0x20000));
    assert(high.Accept(base,0x10000,0x20000,[](uint32_t p,uint32_t n){return p>=0x10000&&uint64_t(p)+n<=0x8002000;}));
    std::puts("PASS active account list: exact user, New Account/transition/malformed vector rejected, committed high pointer, one-use Select.");
}
static void FreshInstallFlow(){
    assert(!std::getenv("UCRR_XBL_SETUP_DIR")&&!std::getenv("UCRR_XBL_CONSOLE_FILE"));
    const auto folder=std::filesystem::temp_directory_path()/("burner-online-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    std::filesystem::create_directory(folder);
    const auto console=folder/"console.txt";
    {std::ofstream out(console);out<<"serial=123456789012\nmac=02:00:00:00:00:01\nhdd_key="<<std::string(32,'1')<<"\nonline_key="<<std::string(32,'2')<<"\n";}
    _putenv_s("UCRR_XBL_CONSOLE_FILE",console.string().c_str());
    _putenv_s("UCRR_XBL_SETUP_DIR",folder.string().c_str());
    Server service;service.approved=true;
    auto transport=[&](const char* method,const std::string& route,const Json& body,const std::string& token){
        auto answer=service(method,route,body,token);if(route=="/api/xbl/device/start")answer["interval"]=1;return answer;
    };
    for(bool installed:{false,true}){
        if(installed)_putenv_s("UCRR_XBL_ACCOUNT_NAME","Tester");
        {Client client(transport,RuntimeConsole()->ProvisionFields());
         assert(client.Submit({Action::SignIn}));
         const auto deadline=GetTickCount64()+5000;
         View view;
         do{Sleep(20);view=client.Snapshot();}while(!view.game_ready&&view.error.empty()&&GetTickCount64()<deadline);
         assert(view.game_ready&&view.error.empty()&&view.restart_game==!installed);
        }
        std::ifstream input(folder/"pending.json");Json request;input>>request;
        assert(request["serial"]=="123456789012"&&request["gamertag"]=="Tester"&&request["guest_ip"]=="192.168.77.2");
        assert(request["disk"].get<std::string>().size()==13312);
    }
    assert(std::count(service.routes.begin(),service.routes.end(),"/api/v1/provision")==1);
    auto saved=TakeRestartSession();assert(saved["username"]=="Tester"&&!std::filesystem::exists(RestartPath()));
    Account resumed(std::ref(service));resumed.RestoreSession(saved,1);assert(resumed.view.username=="Tester"&&resumed.view.error.empty());
    service.status=401;try{resumed.RestoreSession(saved,2);assert(false);}catch(const Failure&){}assert(resumed.view.username.empty());service.status=0;
    SaveRestartSession(saved);
    {std::ifstream f(RestartPath(),std::ios::binary);std::string encrypted((std::istreambuf_iterator<char>(f)),{});assert(encrypted.find("private-session")==std::string::npos);}
    _putenv_s("UCRR_XBL_RESUME","1");
    {Client client(transport,RuntimeConsole()->ProvisionFields());const auto end=GetTickCount64()+5000;View v;
     do{Sleep(20);v=client.Snapshot();}while(v.username.empty()&&v.error.empty()&&GetTickCount64()<end);
     assert(v.username=="Tester"&&v.game_ready&&!v.restart_game&&!std::filesystem::exists(RestartPath()));}
    _putenv_s("UCRR_XBL_RESUME","");
    assert(std::count(service.routes.begin(),service.routes.end(),"/api/v1/provision")==1);
    {std::ofstream f(RestartPath(),std::ios::binary);f<<"malformed";}
    try{TakeRestartSession();assert(false);}catch(const Failure&){}assert(!std::filesystem::exists(RestartPath()));
    std::puts("PASS encrypted restart: one-use DPAPI handoff, server validation, invalid token/file rejection, no repeat provisioning.");
    _putenv_s("UCRR_XBL_ACCOUNT_NAME","");_putenv_s("UCRR_XBL_SETUP_DIR","");_putenv_s("UCRR_XBL_CONSOLE_FILE","");
    std::filesystem::remove_all(folder);
}

int main(){RestartAccountSelection();AchievementService();FreshInstallFlow();PicturePersistence();PictureImageDecode();Protocol();NativeSessions();HotkeysAndUi();CancelInFlight();rexglue_guide::GuideFixture::Run();rexglue_guide::GuideFixture::Pictures();rexglue_guide::GuideFixture::AchievementPopups();std::puts("PASS Guide: auth, native host/join requests, session invalidation, cancellation, actual RexLiveless UI, XB Online actions, draft recovery, local per-profile picture persistence and keyboard/controller/mouse chooser.");}
