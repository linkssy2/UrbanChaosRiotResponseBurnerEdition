#ifdef NDEBUG
#undef NDEBUG
#endif
#include "xbe_roll_call_cinematics.h"
#include "xbe_roll_call_events.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

using roll_call::Cinematic;
namespace fs=std::filesystem;

struct Script {
    struct Owner {std::string kind="SimpleCutscene";roll_call::Vec position{},forward{0,0,1};};
    std::vector<Owner> entities{Owner{}};
    bool present=true;
    unsigned finishes=0;
    bool may=false,target=false;
    enum class Outcome {Running,Failed,Complete};
    Outcome outcome=Outcome::Running;
    unsigned reports=0;
    void Cue(unsigned id){assert(id==0x66b9a721u);++reports;}
    bool Active(unsigned i){return (!i&&present)||(i==1&&target);}
    void FinishCutscene(unsigned i){assert(Active(i));++finishes;present=false;}
};

static std::string fixture(){
    std::string data="RCCINE01";
    auto add=[&](auto value){
        data.append(reinterpret_cast<const char*>(&value),sizeof(value));
    };
    add(0);add(3);add(1);add(2.f);add(36.f);
    add(roll_call::Vec{10,20,30});
    for(int i=0;i<3;++i){
        add(.5f*i);add(i?1:0);
        add(roll_call::Vec{0,10.f*i,0});
        add(roll_call::Vec{0,0,1});
        add(roll_call::Vec{0,1,0});
        for(int j=0;j<3;++j)add(int16_t(i*3+j));
    }
    return data;
}

static void synthetic(){
    Cinematic c;
    Script s;
    auto read=[&](std::string data,unsigned n=1){std::istringstream in(data);return c.Load(in,n);};
    const auto data=fixture();
    for(unsigned i=0;i<data.size();++i)assert(!read(data.substr(0,i)));
    assert(!read(data+"x")&&!read(data,2));
    assert(read("RCCINE01",0)&&!c.Step(0,s));
    assert(read(data)&&c.poses.size()==12&&c.poses[7]==0&&c.poses[10]==8);
    c.Reset(1);assert(!c.Step(.25f,s)&&s.finishes==0);
    c.Reset(0);
    s.present=false;assert(!c.Step(1,s));
    s.present=true;
    assert(c.Step(.5f,s)&&c.frame==0&&c.eye.y==0&&c.blend==.5f);
    assert(c.Step(1,s)&&c.frame==1&&c.eye.y==15&&c.blend==.5f);
    assert(!c.Step(.5f,s)&&!c.active&&s.finishes==1);
    assert(!c.Step(0,s,true)&&s.finishes==1);
    s.present=true;c.Reset(0);
    assert(!c.Step(0,s,true)&&s.finishes==2);

    std::string ending="RCCEND01";
    ending.append(4,'\0');
    ending.push_back(1);
    ending.append(3,'\0');
    assert(!read(ending)&&!read(ending.substr(0,15),0)&&!read(ending+"x",0));
    assert(!read(std::string("RCCEND01")+std::string(8,'\0'),0));
    assert(read(ending,0));
    s.entities={{"EndOfLevelCamera",{1,3,4}},{"GenericButton",{4,3,8}}};
    s.may=s.present=s.target=true;
    assert(!c.Step(1,s)&&!c.active&&!c.Ending(10,s));
    s.outcome=Script::Outcome::Failed;
    assert(!c.Ending(10,s)&&!c.ending&&!c.Fade()&&!s.reports);
    s.outcome=Script::Outcome::Complete;
    assert(!c.Ending(4.5f,s)&&!c.Fade());
    assert(!c.Ending(.5f,s)&&c.Fade()==.5f&&!s.reports);
    assert(c.Ending(.5f,s)&&c.Fade()==1&&c.ending&&!c.active&&s.reports==1);
    assert(c.eye.x==1&&std::abs(c.forward.x-.6f)<.001f&&c.up.y==1);
    assert(c.Ending(.5f,s)&&c.Fade()==.5f);
    assert(c.Ending(10,s)&&!c.Fade()&&s.reports==1);
    c.Reset(1);
    assert(!c.ending&&!c.Fade());
    s.target=false;
    assert(c.Ending(6,s)&&c.forward.z==1&&s.reports==2);
    assert(read("RCCINE01",0)&&!c.Ending(10,s)&&!c.Fade()&&s.reports==2);
}

static void actualMay(const fs::path& folder){
    std::ifstream movie(folder/"2-01.rccine",std::ios::binary);
    std::ifstream script(folder/"2-01.rcevt",std::ios::binary);
    roll_call::Events events;
    Cinematic c;
    assert(events.Load(script,2)&&events.may&&c.Load(movie,0));
    assert(!c.Step(0,events)&&!c.Ending(10,events));
    if(fs::file_size(folder/"2-01.rccine")==8)return; // Original camera-less import.
    for(unsigned start:{0,1}){
        events.Reset(start);c.Reset(start);
        assert(events.Active(243));
        events.cues.clear();
        events.outcome=roll_call::Events::Outcome::Complete;
        assert(!c.Ending(4.5f,events)&&!c.Fade());
        assert(c.Ending(1,events)&&c.Fade()==1);
        assert(c.eye.x==6440&&c.eye.y==840&&c.eye.z==12290&&c.forward.z<0);
        assert(c.Ending(1,events)&&!c.Fade()&&!c.active);
        assert(events.cues.size()==1&&events.cues.front().id==0x66b9a721u);
    }
    std::puts("PASS May end camera, both starts, fade and news report");
}

static void actual(const fs::path& camera,const fs::path& mission,const std::string& stem){
    Cinematic c;
    roll_call::Events events;
    std::ifstream scene(camera/(stem+".rcscene"),std::ios::binary);
    std::ifstream movie(camera/(stem+".rccine"),std::ios::binary);
    std::ifstream script(mission/(stem+".rcevt"),std::ios::binary);
    uint32_t header[10]{};
    assert(scene.read(reinterpret_cast<char*>(header),sizeof(header)));
    const auto level=stem.starts_with("oct-")?stem.substr(4):stem;
    assert(events.Load(script,level=="4-01"?2:3));
    assert(c.Load(movie,header[2])&&c.actor==header[7]&&header[6]==1&&c.fov==36);
    assert(events.Active(c.actor));
    unsigned flag=level=="1-01"?51:level=="12-01"?46:level=="2-01"?59:0;
    for(unsigned rate:{30,60,120,144}){
        events.Reset(0);c.Reset(0);
        unsigned calls=0;
        while(c.Step(1.f/rate,events)){
            assert(c.active&&c.blend>=0&&c.blend<=1&&size_t(c.frame+2)*4*header[2]<=c.poses.size());
            assert(std::fabs(std::hypot(c.forward.x,c.forward.y,c.forward.z)-1)<.001);
            assert(++calls<25*rate);
        }
        assert(!events.Active(c.actor)&&!c.active&&std::fabs(c.duration-calls/float(rate))<1.01f/rate);
        assert(!events.FinishCutscene(c.actor));
        if(flag)assert(events.Flag(flag));
    }
    events.Reset(0);c.Reset(0);
    assert(events.Active(c.actor)&&!c.Step(0,events,true)&&!events.Active(c.actor));
    if(flag)assert(events.Flag(flag));
    std::printf("%s %.3fs %u vertices, playback at 30/60/120/144 Hz and skip passed\n",stem.c_str(),c.duration,header[2]);
}

int main(int argc,char** argv){
    synthetic();
    if(argc>3)return 2;
    if(argc>1)for(auto level:{"1-01","12-01","2-01","3-01","4-01"})
        actual(argv[1],argc==2?argv[1]:argv[2],argc==2?std::string(level):"oct-"+std::string(level));
    if(argc==2){
        const auto may=fs::path(argv[1]).parent_path()/"may";
        if(fs::exists(may/"2-01.rccine"))actualMay(may);
    }
}
