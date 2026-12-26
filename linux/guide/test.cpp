#include "guide_client.h"
#include "xbe_online_guide_input.h"
#include "xbe_online_gamerpic.h"
#include "guide/desktop.h"
#include "guide/setup.h"
#include <cstdio>
#include <future>

// Synthetic transport only. Never construct the live GuideClient or open URLs.
using namespace trial_online;
namespace fs=std::filesystem;
#define CHECK(test) do{if(!(test)){std::fprintf(stderr,"Guide check failed at line %d\n",__LINE__);std::abort();}}while(0)
void TrialGraphicsInputChanged(){}

static void requests() {
    using linux_http::Host;
    CHECK(!Host("GET","/api/xbl/device/start",""));
    CHECK(!Host("POST","/api/xbl/device/start","unwanted"));
    CHECK(!Host("POST","/api/v1/provision",""));
    CHECK(!Host("POST","/api/v1/provision","a\nb"));
    CHECK(!Host("POST","/api/v1/provision\r","fixture"));
    CHECK(!Host("GET","/api/profile/../achievements","fixture"));
    CHECK(!Host("GET","/api/profile/a/b/achievements","fixture"));
    CHECK(!Host("GET","https://xb.live/api/xbl/invites","fixture"));
    CHECK(std::string_view(Host("POST","/api/v1/provision","fixture"))=="https://online.xb.live");
    linux_http::Response response;
    char object[]="{}";
    CHECK(response.Append(object,1,2,&response)==2);
    CHECK(response.Parse(200).is_object());
    CHECK(!response.Append(object,1,response.limit,&response));
    try{response.Parse(302);CHECK(false);}catch(const Failure& e){CHECK(e.status==302);}
    response.text="[]";
    try{response.Parse(200);CHECK(false);}catch(const Failure& e){CHECK(e.status==0);}
}

static void account() {
    unsigned polls=0,achievements=0;
    Account a([&](const char* verb,const std::string& path,const Json& body,const std::string& token)->Json{
        auto host=linux_http::Host(verb,path,token);
        CHECK(host && std::string_view(host)=="https://xb.live");
        if(path=="/api/xbl/device/start")
            return {{"user_code","TEST-ONLY"},{"poll_token","fixture"},{"interval",1},{"expires_in",60}};
        if(path=="/api/xbl/device/poll"){
            CHECK(body.at("poll_token")=="fixture");
            if(!polls++)return {{"status","pending"}};
            return {{"status","approved"},{"username","Test A"},{"sessionKey","fake"}};
        }
        CHECK(token=="fake");
        if(path=="/api/xbl/messageable-friends")return {{"friends",Json::array({{{"username","Friend"}}})}};
        if(path=="/api/xbl/friends/requests")return {{"incoming",Json::array()}};
        if(path=="/api/xbl/messages/conversations")return {{"conversations",Json::array()}};
        if(path=="/api/xbl/invites")return {{"invites",Json::array({{{"titleId","534300F7"},{"from","Friend"}}})}};
        CHECK(path=="/api/profile/Test%20A/achievements");
        Json row={{"id",1},{"points",10},{"name","Offline"},{"description","Test"},{"earned",achievements++>0}};
        return {{"groups",Json::array({{{"displayName","Fixture"},{"achievements",Json::array({row})}}})}};
    });
    a.Execute({Action::SignIn},0);
    CHECK(a.view.pending && a.view.code=="TEST-ONLY");
    a.Execute({},1);
    CHECK(a.view.pending);
    a.Execute({},2);
    CHECK(!a.view.pending && a.view.code.empty() && a.view.username=="Test A" && a.view.error.empty());
    CHECK(a.view.friends.size()==1 && a.view.invites.size()==1 && a.view.invites.front().title_id=="534300F7");
    CHECK(a.view.achievements.size()==1 && a.view.achievement_unlocks.empty());
    a.Execute({Action::Achievements},3);
    a.Execute({Action::Achievements},4);
    CHECK(a.view.achievement_revision==1 && a.view.achievement_unlocks.size()==1);
    a.Execute({Action::SignOut},5);
    CHECK(a.view.username.empty() && a.view.achievements.empty() && a.view.friends.empty());
    a.Execute({Action::SignIn},6);
    a.Execute({},66);
    CHECK(!a.view.pending && !a.view.error.empty() && a.view.code.empty());

    // A late reply cannot repopulate the Guide after sign-out.
    using namespace std::chrono_literals;
    std::promise<void> sent,release;
    Client client([&](const char*,const std::string&,const Json&,const std::string&)->Json{
        sent.set_value();release.get_future().wait();
        return {{"user_code","TEST"},{"poll_token","fixture"},{"interval",60},{"expires_in",60}};
    });
    CHECK(client.Submit({Action::SignIn}));
    CHECK(sent.get_future().wait_for(5s)==std::future_status::ready);
    CHECK(client.Submit({Action::SignOut}));
    release.set_value();
    for(int i=0;i<500 && client.Snapshot().busy;++i)std::this_thread::sleep_for(5ms);
    CHECK(!client.Snapshot().busy && client.Snapshot().code.empty());
}

static void pictures() {
    char temporary[]="/tmp/uc-guide.XXXXXX";
    CHECK(mkdtemp(temporary));
    const fs::path directory(temporary);
    auto file=directory/"fixture.bmp";
    // 3x1 RGB bitmap. Center square should retain only the green pixel.
    unsigned char bmp[66]={'B','M',66,0,0,0,0,0,0,0,54,0,0,0,40,0,0,0,3,0,0,0,1,0,0,0,1,0,24};
    bmp[54]=bmp[58]=bmp[62]=255;
    WriteNewFile(file,reinterpret_cast<char*>(bmp),sizeof bmp);
    std::vector<uint8_t> bytes,pixels;
    CHECK(LoadGamerpicImage(file.c_str(),bytes));
    CHECK(bytes.size()==Gamerpics::kBytes);
    for(size_t i=0;i<bytes.size();i+=4)
        CHECK(bytes[i]==0&&bytes[i+1]==255&&bytes[i+2]==0&&bytes[i+3]==255);
    fs::create_symlink(file,directory/"link");
    CHECK(!LoadGamerpicImage((directory/"link").c_str(),pixels));
    Gamerpics p(directory/"choices");
    CHECK(p.SetCustom("Test A",bytes) && p.Set("Test B",1));
    CHECK(p.Get("test a")==9 && p.Custom("TEST A",pixels) && pixels==bytes);
    CHECK(p.Get("Test B")==1 && !p.Custom("Test B",pixels) && p.Get("")==-1);
    CHECK((fs::status(directory/"choices").permissions()&(fs::perms::group_all|fs::perms::others_all))==fs::perms::none);
    fs::remove_all(directory);
}

static void guest() {
    char temporary[]="/tmp/uc-console.XXXXXX";
    CHECK(mkdtemp(temporary));
    const fs::path directory(temporary);
    const auto file=directory/"console.txt",pending=directory/"pending.json";
    CHECK(setenv("UCRR_XBL_SETUP_DIR",directory.c_str(),1)==0);
    CHECK(setenv("UCRR_XBL_CONSOLE_FILE",file.c_str(),1)==0);
    std::string identity="serial=123456789012\nmac=02:11:22:33:44:55\nhdd_key="+std::string(32,'a')+
                         "\nonline_key="+std::string(32,'b')+"\n";
    WriteNewFile(file,identity.data(),identity.size());
    CHECK(chmod(file.c_str(),0644)==0);
    try{LoadConsole(file);CHECK(false);}catch(const std::runtime_error&){}
    CHECK(chmod(file.c_str(),0600)==0);
    CHECK(GuideConsole().size()==4 && !fs::exists(pending));
    GameAccount fixture;
    fixture.gamertag="Fixture";
    fixture.guest_ip="192.168.77.99";
    fixture.xuid="1234567890abcdef";
    fixture.user_key.fill(0x11);
    fixture.machine_key.fill(0x22);
    StageGameAccount(fixture);
    std::string serialized;
    CHECK(ReadFile(pending,16384,serialized,true,AT_FDCWD,true));
    const auto data=Json::parse(serialized);
    CHECK(data.size()==4 && data.at("gamertag")=="Fixture" && data.at("guest_ip")==fixture.guest_ip);
    CHECK(data.at("serial")=="123456789012" && data.at("disk").get<std::string>().size()==13312);
    fs::remove(pending);
    fs::rename(file,directory/"original");
    fs::create_symlink(directory/"original",file);
    try{StageGameAccount(fixture);CHECK(false);}catch(const std::runtime_error&){}
    CHECK(!fs::exists(pending));
    fs::remove_all(directory);
}

int main(){
    CHECK(unsetenv("UCRR_XBL_ACCOUNT_NAME")==0);
    requests();
    account();
    pictures();
    guest();
    CHECK(TrialOnlineGuideHotkey(0x100,0x79,0) && TrialOnlineGuideOpen());
    CHECK(TrialOnlineGuideHotkey(0x100,0x79,1<<30) && TrialOnlineGuideOpen());
    TrialOnlineGuideSetOpen(false);
    TrialOnlineToastBounds(true,5,5,50,50);
    CHECK(TrialOnlineGuideHotkey(0x201,0,(10<<16)+10) && trial_online_achievement_open);
    CHECK(TrialOnlineGuideHotkey(0x202,0,0) && TrialOnlineGuideOpen());
    std::puts("Offline Guide transport, sign-in, sign-out, notifications, pictures and guest setup passed");
}
