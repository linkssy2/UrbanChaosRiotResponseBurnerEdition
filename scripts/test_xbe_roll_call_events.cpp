#ifdef NDEBUG
#undef NDEBUG
#endif
#include "xbe_roll_call_events.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

using roll_call::Events;
using roll_call::Vec;
using Outcome=Events::Outcome;
constexpr Vec away{100000,100000,100000};

// Single PLAYER zone with initial, enter, exit and a two-flag condition.
static std::string fixture(bool loop=false,int finalOp=10,bool lights=false,int card=-1,bool may=false){
    std::string data="RCEVENT1";
    auto put=[&](std::initializer_list<int32_t> values){
        data.append(reinterpret_cast<const char*>(values.begin()),4*values.size());
    };
    auto number=[&](float v){ data.append(reinterpret_cast<const char*>(&v),4); };
    put({may?9:11,5,lights?5:card>=0?2:1,1,0});number(4);number(4.55f);
    put({1,0});
    for(int i=0;i<16;i++)number(i%5==0?1.f:0.f);
    put({-1,-1,-1,-1,-1,-1,-1,10});data+="Mainplayer";
    put({0,0,0, 0,0,0});
    auto item=[&](const std::string& kind,float x,int value=0,const std::string& role=""){
        put({1,value});
        for(int i=0;i<16;++i)number(i==12?x:i%5==0?1.f:0.f);
        put({-1,-1,-1,-1,-1,-1,-1,int32_t(kind.size())});data+=kind;
        put({0,0,int32_t(role.size())});data+=role;put({0,0,0});
    };
    if(lights){
        item("LightFittingOmniLight",100);
        item("LightFitting",10);
        item("LightFitting",20);
        item("LightFittingController",0);
    }else if(card>=0)item("ScreenMessage",0,card,card?"HUD card":"");
    put({37,1,0,1,0,3});
    for(float f:{-10.f,0.f,-10.f,10.f,100.f,10.f})number(f);
    put({0,0,1,1,2,2, 4,3,1});
    put({1,loop?5:10,0, 3,card>=0?22:10,1,21});number(.5f);put({10,2});
    put({1,11,1, 1,finalOp,finalOp==10?4:-1});
    for(int i=0;i<3;i++)put({0,1,i,0,99});
    put({0,2,1,1,2,1, 1,1,3,0,99});
    if(lights){
        data+="RCOPS001";put({0,0,0});
        data+="RCFIRE01";put({0});
        data+="RCVFX001";put({0,4});
        auto volume=[&](int id,std::array<float,6> params){
            put({id});
            for(float f:params)number(f);
        };
        volume(1,{1,1,1,.5f,50,150});
        volume(2,{1,0,1,1,0,1});
        volume(3,{1,0,1,1,1,1});
        volume(4,{10,10,10,0,2,3});
    }
    return data;
}

static void synthetic(){
    Events e;
    auto bytes=fixture();
    auto read=[&](std::string data){std::istringstream in(data);return e.Load(in,1);};
    for(size_t n=0;n<bytes.size();++n)assert(!read(bytes.substr(0,n))&&!e.initialized);
    assert(!read(bytes+"x"));
    assert(!read(std::string(1024*1024+1,'x')));
    assert(!read(fixture(true)));
    assert(read(bytes)&&e.initialized&&e.ready&&e.Active(0)&&e.Flag(0));
    assert(!e.Active(1)&&!e.Flag(5)&&!e.Enabled(1)&&!e.Operate(100)&&!e.Remove(100));
    e.Step(0,{});
    assert(e.Flag(1)&&!e.Flag(2)&&!e.Flag(4));
    e.Step(.25f,{});assert(!e.Flag(2));
    e.Step(.25f,{});assert(e.Flag(2)&&e.Flag(4));
    e.Step(.01f,away);assert(!e.Flag(1));
    e.Step(.01f,{});assert(!e.Flag(1)); // once
    e.Reset(0);e.Step(0,{});e.Step(.01f,away);e.Step(1,away);
    assert(!e.Flag(1)&&!e.Flag(2)&&!e.Flag(4)); // exit superseded the wait
    assert(!e.Rescue(0)&&!e.RescueStart(99)&&!e.FinishCutscene(0));
    assert(read(fixture(false,10,true))&&e.lamps.size()==1);
    auto& lamp=e.lamps.front();
    assert(lamp.fittings.size()==2&&e.LampScale(lamp)==.5f);
    e.Step(0,{});e.Step(.5f,{});
    // Off takes priority over Flicker while both flags are set.
    assert(lamp.fittings[0].state==1&&e.LampScale(lamp)==0);
    e.Step(.01f,away);
    assert(lamp.fittings[0].state==2&&lamp.fittings[1].state==1);
    e.Step(1,away);
    assert(e.LampScale(lamp)==0);
    e.Reset(0);
    assert(e.LampScale(lamp)==.5f);
    Events::Fitting warning{0,3,0,0,.5f};
    assert(warning.Output(0)==1&&warning.Output(.25f)<.01f&&warning.Output(.5f)==1);
    warning.style=4;
    assert(warning.Output(.425f)>.99f);
    for(int op:{18,19}){
        assert(read(fixture(false,op)));
        e.Step(0,{});assert(e.outcome==Outcome::Running);
        e.Step(.5f,{});assert(e.outcome==(op==18?Outcome::Complete:Outcome::Failed));
        e.Step(.1f,away);assert(e.Flag(1));
        e.Reset(0);assert(e.outcome==Outcome::Running);
    }
    // Imports predating HUD portraits use an empty May record or plain
    // October duration. A malformed cross-edition selector must not unlock gear.
    auto hud=[&](bool may,int item){return read(fixture(false,10,false,item,may));};
    assert(hud(true,0));e.Step(0,{});assert(e.message.empty()&&!e.ThermalAvailable());
    assert(hud(false,8));e.Step(0,{});assert(e.message=="HUD card"&&e.messageIcon==0);
    for(int bad:{1,0x208,0x300,0x307,0x708})assert(!hud(true,bad));
    for(int bad:{0,61,0x108,0x300,0x308,0x808})assert(!hud(false,bad));
    for(bool may:{true,false}){
        assert(hud(may,may?0x308:0x708)&&e.message.empty()&&!e.Active(1));
        e.Step(0,{});
        assert(e.message=="HUD card"&&e.messageTime==8&&e.messageIcon==(may?3:7));
        assert(!e.Active(1)&&!e.ThermalAvailable()&&!e.thermal);
        e.Step(7.75f,{});assert(e.messageTime==.25f);
        e.Step(.25f,{});assert(e.messageTime==0&&e.message.empty()&&e.messageIcon==-1);
        assert(!e.ThermalAvailable()&&!e.thermal);
        e.Reset(0);assert(!e.ThermalAvailable()&&!e.thermal&&e.message.empty());
        e.Step(0,{});assert(e.messageTime==8&&!e.ThermalAvailable());
    }
}

static void run(Events& e,int frames,Vec feet=away){
    for(int i=0;i<frames;++i)e.Step(1.f/60,feet);
    assert(e.initialized);
}

// Optional original sidecars supplied from either conversion, never embedded.
static void actual(const std::filesystem::path& path){
    std::ifstream in(path,std::ios::binary);
    auto key=path.stem().string();
    if(key=="2-01"&&path.parent_path().filename()=="may")key="may";
    if(key.substr(0,4)=="oct-")key.erase(0,4);
    unsigned starts=key=="may"||key=="4-01"?2:3;
    Events e;
    assert(e.Load(in,starts));
    assert(e.may==(key=="may"));
    // Check the original English labels byte-for-byte via FNV-1a without
    // embedding local disc strings in the fixture.
    auto card=[&](unsigned id,unsigned icon,uint32_t expected){
        const auto& row=e.entities.at(id);
        assert(row.kind=="ScreenMessage"&&row.item==((icon<<8)|8)&&!e.Active(id));
        uint32_t hash=2166136261u;
        for(unsigned char c:row.role)hash=(hash^c)*16777619u;
        assert(hash==expected);
    };
    if(key=="may"){
        if(!e.lamps.empty())assert(e.lamps.size()==33);
        card(6,1,0xd989b696);card(86,6,0x8adc2108);card(89,1,0x8c8fc4e0);
        card(111,3,0x40b65d01);card(116,6,0xea396798);card(256,6,0xb9cdd77c);card(344,6,0x6ee298ec);
        assert(e.entities[250].item==20);
        run(e,780);
        assert(e.ready&&!e.ThermalAvailable()&&e.CrewAction(42,1));
        assert(e.message==e.entities[116].role&&e.messageIcon==6&&e.messageTime==8);
        // Re-activation refreshes the same message without creating a duplicate.
        e.Step(.5f,away);assert(e.CrewAction(42,1)&&e.previousMessage.empty()&&e.messageTime==8);
        assert(e.CrewAction(47,0)&&e.ThermalAvailable()&&e.Flag(27)&&!e.thermal);
        assert(e.CrewAction(46,0));
        assert(e.message==e.entities[111].role&&e.messageIcon==3&&e.messageTime==8);
        assert(e.previousMessage==e.entities[116].role&&e.previousIcon==6&&e.previousTime==2);
        e.thermal=true;
        e.Step(2,away);assert(e.previousMessage.empty()&&e.previousIcon==-1&&e.messageTime==6);
        e.Step(.75f,away);assert(e.messageIcon==3);
        e.Step(.25f,away);assert(e.message==e.entities[86].role&&e.messageTime==8);
        assert(e.previousIcon==3&&e.previousTime==2&&e.previousMessage==e.entities[111].role);
        run(e,1,{4970,94,10160});
        assert(e.checkpoint==1&&e.ThermalAvailable()&&e.thermal);
        e.Reset(1);
        assert(e.ThermalAvailable()&&!e.thermal&&e.message.empty()&&e.previousMessage.empty());
        assert(!e.messageTime&&!e.previousTime&&e.messageIcon==-1&&e.previousIcon==-1);
        e.Reset(0);
        // Trigger 70 speaks three lines, two from the same bank. Crossing
        // the narrow volume must neither cancel nor overlap the exchange.
        run(e,780);
        e.cues.clear();
        auto heard=[&](unsigned key){for(auto s:e.cues)if(s.id==key)return true;return false;};
        run(e,1,{6490,94,13690});
        assert(heard(0x688deaee)&&!heard(0x2a88122e)&&!heard(0x28ff6bdd));
        run(e,110);assert(!heard(0x2a88122e));
        run(e,3);assert(heard(0x2a88122e)&&!heard(0x28ff6bdd));
        run(e,195);assert(!heard(0x28ff6bdd));
        run(e,4);assert(heard(0x28ff6bdd));
        e.Reset(0);
        Vec hostage{3323.75f,-65,14967.09f};
        run(e,590,hostage);
        assert(!e.ready&&!e.Active(156)&&!e.Active(169));
        run(e,180,hostage);
        assert(e.ready&&e.Active(156)&&e.Active(169)&&!e.Flag(31));
        assert(!e.Rescue(227)&&e.Remove(169)&&e.Flag(31));
        assert(e.Rescue(227)==2&&e.RescueStart(227)&&e.Flag(35));
        assert(e.message==e.entities[256].role&&e.messageIcon==6);
        assert(heard(0x40000000u+229)); // Harry thanks the player once.
        e.cues.clear();
        assert(e.RescueStart(227)&&!heard(0x40000000u+229));
        run(e,1,{4315,738,7508});
        assert(e.Flag(18));
        run(e,1);assert(!e.Flag(18));
        run(e,1,{4970,94,10160});assert(e.checkpoint==1);
        e.Reset(0);run(e,780);
        run(e,1,{4310,1262,9280});
        unsigned civilian=e.Active(391)?391:203;
        assert(e.Rescue(civilian)==1&&e.RescueStart(civilian));
        e.entities[civilian].position={5058,546,8057};run(e,1);assert(e.Flag(11));
        run(e,1,{6495,94,13038});run(e,270);
        for(auto wave:{std::vector<unsigned>{237,359},{378,97,58},{333,363,271},{301,215},{18,191,296}}){
            for(unsigned i:wave)assert(e.Remove(i));
            if(wave.front()!=18)run(e,240);
        }
        run(e,180);assert(e.Flag(39)&&e.outcome==Outcome::Running);
        run(e,90);assert(heard(0x62599dd3)&&e.outcome==Outcome::Running);
        run(e,510);assert(e.outcome==Outcome::Complete);
    }else if(key=="0-99"){
        assert(e.ready&&e.Flag(22)&&e.Flag(23)&&e.Flag(24)&&e.Flag(7)&&e.ThermalAvailable());
        e.thermal=true;
        e.Step(.25f,away);assert(!e.ThermalActive()&&e.visor==.5f);
        e.Step(.25f,away);assert(e.ThermalActive());
        e.thermal=false;assert(!e.ThermalActive());
        e.Step(.5f,away);assert(e.visor==0);
        assert(e.entities.at(1).item==7&&!e.entities.at(3).hostile&&e.entities.at(15).hostile);
        const auto& rubble=e.entities.at(9);
        assert(rubble.Rubble()&&rubble.Door()&&rubble.item==25&&rubble.destroy==-1);
        assert(e.Active(9)&&!e.Defeated(9)&&e.Remove(9)&&e.Defeated(9)&&!e.Active(9));
        e.Reset(0);
        assert(e.Active(9)&&!e.Defeated(9)&&e.ready&&e.Flag(22));
        assert(e.Rescue(3)==1&&e.RescueStart(3)&&e.RescueStart(3));
    }else if(key=="1-01"){
        run(e,60);
        assert(!e.ThermalAvailable());
        assert(!e.Enabled(1)&&!e.Enabled(178)&&!e.Active(266));
        run(e,5,{-4229,-1286,-5307});assert(!e.Active(266));
        run(e,5,{-4750,-1871,-413});assert(e.Active(1)&&e.Active(180));
        run(e,1,{-2750,-2087,-2559});assert(e.checkpoint==1);
        run(e,1,{650,-1588,-4170});assert(e.checkpoint==2&&!e.Enabled(112));
        e.Reset(0);run(e,60);
        assert(e.FinishCutscene(476)&&e.Flag(51)&&!e.FinishCutscene(476));
        run(e,1,{-5570,-830,-4752});
        assert(!e.Rescue(85)&&e.Remove(85)&&e.outcome==Outcome::Failed);
        e.Reset(0);run(e,60);
        run(e,1,{-5570,-830,-4752});
        assert(e.Remove(61)&&e.Rescue(85)==2&&e.RescueStart(85)&&e.Flag(8));
        run(e,1,{1999,-1186,-3016});assert(e.Rescue(506)==1&&e.RescueStart(506));
        e.entities[506].position={1650,-1538,-6050};run(e,1);assert(e.Enabled(178));
        run(e,1,{168,-1587,-5987});run(e,140);assert(e.outcome==Outcome::Running);
        run(e,20);assert(e.outcome==Outcome::Complete);
    }else if(key=="2-01"){
        card(482,2,0x6ec454db);card(483,2,0x77fde3c3);card(484,6,0xbb3c3a74);card(565,0,0xedba896e);
        run(e,60);assert(e.CrewAction(54,0)&&e.messageIcon==6&&e.message==e.entities[484].role);
        e.Step(7.5f,away);assert(!e.ThermalAvailable()&&e.CrewAction(528,0));
        assert(e.messageIcon==0&&e.message==e.entities[565].role&&e.messageTime==8);
        assert(e.previousIcon==6&&e.previousTime==.5f);
        e.Step(.5f,away);assert(e.previousIcon==-1&&e.previousMessage.empty()&&e.ThermalAvailable());
        e.Reset(0);
        assert(e.Active(73)&&!e.Active(81));
        run(e,60);assert(e.ready&&e.Active(81)&&e.Hittable(108)&&!e.Usable(108));
        assert(e.entities[837].item==50&&e.entities[108].item==0);
        assert(e.Operate(108)&&e.Flag(15)&&!e.Operate(108));
        assert(e.Remove(73)&&!e.Flag(12));
        assert(e.Remove(81)&&e.Flag(12)&&!e.Active(120));
        run(e,130);assert(e.Active(120)&&!e.Flag(17));
        assert(e.Remove(120)&&e.Flag(17));
        assert(!e.Rescue(183)&&e.entities[180].item==150&&e.Remove(180));
        assert(e.messageTime==8&&e.messageIcon==2&&e.message==e.entities[482].role);
        run(e,12);assert(e.Rescue(183)==1&&e.RescueStart(183));
        e.entities[183].position={-671,-148,95};run(e,1);
        assert(e.Flag(35)&&e.Flag(81)&&e.outcome==Outcome::Running);
    }else if(key=="3-01"){
        card(780,7,0x3747b9f3);card(781,7,0xe32cb058);card(1245,7,0x14a2d26e);card(1246,7,0x76d33040);
        run(e,60);assert(e.CrewAction(55,1));
        e.Step(.25f,away);assert(e.message!=e.entities[781].role);
        e.Step(.25f,away);assert(e.message==e.entities[781].role&&e.messageIcon==7&&e.messageTime==8);
        assert(e.ThermalAvailable()&&!e.thermal);
        e.Reset(0);
        run(e,60);
        for(unsigned id:{11,18,28,537,686})assert(e.Remove(id));
        assert(e.Flag(80));
        run(e,1,{700,512,-1350});assert(e.checkpoint==1);
        run(e,1,{5800,112,-6650});assert(e.checkpoint==2);
        e.Reset(2);run(e,180);assert(e.Flag(80));
        auto rescue=[&](){
            e.Reset(0);run(e,120);run(e,1,{10400,712,-4640});
            assert(e.landingZone==465&&e.Rescue(281)==1&&e.RescueStart(281));
            e.LandingFire(true);run(e,720);
            assert(e.Flag(41)&&!e.Flag(42)&&e.countdown>175&&e.countdown<=180);
        };
        rescue();run(e,11040);assert(e.outcome==Outcome::Failed);
        rescue();
        const Vec pad{12310,1544,-4675};
        e.entities[281].position=pad;run(e,60,pad);assert(e.Flag(78)&&!e.Flag(46));
        e.LandingFire(false);run(e,1800,pad);assert(e.outcome==Outcome::Complete);
    }else if(key=="4-01"){
        run(e,60);
        assert(e.ThermalAvailable());
        assert(e.Hittable(341)&&e.Operate(341)&&e.Flag(24));
        run(e,1,{-18,-88,3914});assert(e.Active(97));
        run(e,1,{-16242,577,13181});run(e,1,{-15562,602,13159});
        assert(e.Rescue(353)==2&&e.RescueStart(353));
        run(e,1,{-12949,-88,6579});run(e,250);
        for(unsigned i:{458,466,442,411})assert(e.Remove(i));
        run(e,1);assert(e.Enabled(217)&&e.Flag(32));
        e.entities[353].position={-13199,30,5730};run(e,70);
        assert(e.outcome==Outcome::Complete);
    }else if(key=="12-01"){
        run(e,120);
        assert(!e.ThermalAvailable());
        assert(e.entities[132].item==10&&e.Usable(132)&&e.Operate(132)&&e.Flag(33)&&!e.Flag(32)&&e.Enabled(65));
        run(e,1,{988,-460,5930});assert(e.checkpoint==1);
        run(e,1,{2822,-40,-1940});assert(e.checkpoint==2);
        e.Reset(0);run(e,120);
        assert(e.FinishCutscene(243)&&e.Flag(46));
        run(e,1,{2955,83,-1519});assert(!e.Rescue(121)&&e.Remove(116));
        assert(e.RescueStart(121)&&e.Flag(67));
        run(e,1,{5231,232,2583});assert(e.Flag(65)&&e.outcome==Outcome::Running);
        run(e,495);assert(e.outcome==Outcome::Running);
        run(e,5);assert(e.outcome==Outcome::Complete);
    }
    for(unsigned j=0;j<starts;++j){
        e.Reset(j);run(e,900);assert(e.ready);
    }
    std::printf("Events verified %s, %zu records\n",path.string().c_str(),e.entities.size());
}

int main(int argc,char** argv){
    synthetic();
    for(int i=1;i<argc;++i)actual(argv[i]);
}
