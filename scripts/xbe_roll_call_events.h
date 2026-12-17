#pragma once
#include "xbe_roll_call_walk.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <istream>
#include <string>
#include <utility>

// Private Roll Call state. Outcomes affect the prototype only. Entity and
// trigger IDs retain their disc indices. No campaign or save writes.
namespace roll_call {
enum SoundCue : unsigned {
    PistolLoad=0x50000001, ShotgunLoad, RifleLoad, MachinePistolLoad, ShieldUp, ShieldDown,
    EnemyPistol, EnemyShotgun, FireOut, MolotovBurst, GrenadeBurst, Footstep, HitFlesh,
    HitWall, ActorDeath, PlayerHit, FireNear, FireFar, BruteDeath, GunFloorRattle, BatDrop,
    PistolCock
};
struct Events {
    struct Entity {
        std::array<float,16> matrix{};
        Vec position{},forward{},fireSize{};
        std::string kind,name,asset,role;
        unsigned item=0;
        bool hostile=false;
        unsigned bits=0;
        int create=-1,finish=-1,begin=-1,operate=-1,destroy=-1,restart=-1,post=-1;
        bool Rubble() const{
            return item&&destroy<0&&kind=="BreakableProp"&&
                   asset==R"(Assets_Scene_items\02-01\SIM_Debris\SIM_Debris_skin.amf)";
        }
        bool Door() const{
            return (item&&destroy>=0&&(kind=="BreakableProp"||kind=="ISEBreakable"))||Rubble();
        }
        bool Elevator() const{
            return kind=="AnimatingProp"&&name=="AnimatingProp_elevator"&&
                   asset==R"(Assets_Scene_items\04-01\SIS_elevator\SIS_elevator_skin.amf)";
        }
    };
    std::vector<Entity> entities;
    enum Preset : int {
        Blast=-1, Smoke=-2, Flame=-4, Dust=-5, Splash=-8, Spray=-9, Gas=-10,
        Pipe=-12, Riot=-17, Blood=-22, Trail=-24, Pistol=-26,
        Concrete=-28, Wood=-29, GreyDust=-30, Sparks=-31, SmallFlame=-32,
        Shotgun=-34, Taser=-37, Last=-39
    };
    static int PresetGroup(int key){
        if(key>=0)return key;
        if(key>=-3)return Blast;
        if(key==Dust)return Dust;
        if(key>=-7)return Flame;
        if(key>=Spray)return key;
        if(key>Pipe)return Gas;
        if(key>Riot)return Pipe;
        if(key>Blood)return Riot;
        if(key>Trail)return Blood;
        if(key>Pistol)return Trail;
        if(key>Concrete||key==-33)return Pistol;
        if(key>=SmallFlame)return key;
        return key>Taser?Shotgun:Taser;
    }
    struct Emitter {int id;unsigned additive;std::array<float,32> data;};
    struct Volume {unsigned id;std::array<float,6> data;};
    struct Fitting {
        unsigned id,style,initial,state;
        float interval,brokenAt=0;

        float Output(float age) const{
            if(state==1)return 0;
            if(state==2){
                // 0x261f20: a short burst, then permanent darkness. Use a
                // repeatable per-fitting seed in place of guest random draws.
                const float elapsed=std::max(0.f,age-brokenAt);
                const unsigned seed=id*2654435761u;
                const float remaining=.1f+.875f*float(seed>>16)/65535.f-elapsed;
                if(remaining<=0)return 0;
                const float rnd=float((seed+unsigned(elapsed*60)*2246822519u)>>16)/65535.f;
                const float pulse=(int(2/(remaining+.1f))&1)?.1f+rnd*(3*remaining-.1f):0.f;
                return pulse+(elapsed<.075f?2.f:0.f);
            }
            if(!style)return 1;
            // 0x261794: style phase uses seconds divided by Interval. The
            // console offsets each fitting by the low bits of its address.
            const float t=(age+float(id&4095))/interval;
            if(style==1){
                float x=.2f*(std::sin(.2f*t)+std::sin(t)+std::sin(13*t)+std::sin(19*t)+std::sin(31*t));
                return std::max(0.f,x*x*x*x*x);
            }
            if(style==2)return .6f+.05f*(std::sin(t)+std::sin(176*t)+std::sin(23*t)+
                                         std::sin(29*t)+std::sin(61*t));
            auto flash=[](float time){
                float x=1.f-(time-std::floor(time));
                float square=x*x,fourth=square*square;
                return square*fourth*fourth;
            };
            return style==3?flash(t):std::max(flash(t),flash(t+.15f));
        }
    };
    struct Lamp {
        Volume source;
        std::vector<Fitting> fittings;
    };
    std::vector<Lamp> lamps;
    std::vector<Volume> lightControllers;
    float LampScale(const Lamp& lamp) const{
        if(lamp.fittings.empty())return 1;
        // 0x26d634: multiple fittings contribute to a single omni light.
        float total=0;
        for(const auto& f:lamp.fittings)if(Active(f.id))total+=f.Output(Age(f.id));
        return total/float(lamp.fittings.size());
    }
    std::vector<Volume> shakes;
    std::vector<Emitter> emitters;
    std::vector<uint8_t> surfaces;
    std::vector<Volume> volumes;
    float Age(unsigned i)const{return tasks[i].age;}
    struct Sound {unsigned id;Vec position{};bool positional=false;};
    std::vector<Sound> cues;
    void Cue(unsigned i){if(cues.size()<64)cues.push_back({i});}
    void CueAt(unsigned i,Vec p){if(cues.size()<64)cues.push_back({i,p,true});}
    enum class Outcome { Running, Complete, Failed };
    Outcome outcome=Outcome::Running;
    std::string message,previousMessage;
    float messageTime=0,previousTime=0,countdown=-1;
    int messageIcon=-1,previousIcon=-1;
    bool thermal=false;
    float visor=0;
    int landingZone=-1;
    Vec landingSize{};
    bool initialized=false,may=false,ready=false;
    unsigned checkpoint=0;
    // Both PS2 controllers feed 0.8 * 6.25 m/s to the grounded state
    // (May 0x1eb4e8, 0x299124, 0x3916a4; October 0x1f1240, 0x3021ec, 0x3bfacc).
    // The level editor's pair of floats is not the player's velocity.
    static constexpr float strafeSpeed=500,forwardSpeed=500;

    bool Active(unsigned i) const { return i<entities.size()&&tasks[i].active; }
    bool Defeated(unsigned i) const { return i<entities.size()&&tasks[i].defeated; }
    bool Flag(unsigned i) const { return i<flags.size()&&flags[i]!=0; }
    // Player equipment checks game flag 7. The May map remaps it to local 27.
    bool ThermalAvailable() const { return Flag(may?27:7); }
    bool ThermalActive() const { return thermal&&ThermalAvailable()&&(may||visor>=1); }
    bool Enabled(unsigned i) const { return i<zones.size()&&zones[i].enabled; }
    bool Usable(unsigned i) const { return ready&&Active(i)&&!tasks[i].used&&(entities[i].bits&4); }
    bool Hittable(unsigned i) const { return ready&&Active(i)&&!tasks[i].used&&(entities[i].bits&8); }
    bool Operated(unsigned i) const { return Active(i)&&tasks[i].used; }
    bool WaitingForRescue(unsigned i) const { return i<links.size()&&links[i].guard>=0&&!Operated(i); }
    bool RescueAction(unsigned i,unsigned owner) const {
        return i<links.size()&&links[i].owner==int(owner);
    }
    void Voice(unsigned i){
        if(i<entities.size())Cue(0x40000000u+i);
    }
    bool FinishCutscene(unsigned i){
        if(!Active(i)||entities[i].kind!="SimpleCutscene")return false;
        unsigned end=entities[i].item;
        if(end)flags[end-1]=1;
        Retire(i,false);
        return true;
    }
    void LandingFire(bool burning){
        if(landingZone<0||!Active(unsigned(landingZone)))return;
        flags[hot]=burning;
        flags[clear]=!burning;
    }
    unsigned Rescue(unsigned i) const {
        if(!ready||outcome!=Outcome::Running||!Active(i))return 0;
        const auto& link=links[i];
        if(link.guard>=0&&!tasks[link.guard].defeated)return 0;
        if(link.gate>=0&&!tasks[i].unlocked&&!Flag(link.gate))return 0;
        return link.mode;
    }
    bool RescueStart(unsigned i){
        if(!Rescue(i))return false;
        Task& t=tasks[i];
        if(t.used)return true; // Dropping and picking up must not replay a scene.
        const auto& link=links[i];
        if(link.first>=0){
            if(!Start(unsigned(link.owner),link.first))return false;
            Voice(unsigned(link.owner));
            tasks[link.owner].follow=link.second;
        }
        t.used=t.unlocked=true;
        Drain();
        return true;
    }
    void BeginUse(unsigned i){
        if(!Usable(i)||tasks[i].begun||entities[i].begin<0)return;
        tasks[i].begun=Start(i,entities[i].begin);
        Drain();
    }
    bool Operate(unsigned i){
        if(!Usable(i)&&!Hittable(i))return false;
        Dispatch(i);
        Drain();
        return true;
    }
    // 4-01's escorted hotel manager operates the lift via a separate
    // InteractiveScriptedBehaviour after the player enters its trigger.
    bool OperateLift(){
        if(!ready||outcome!=Outcome::Running||!Active(382)||!entities[382].Elevator()||
           !Operated(353)||!Flag(46)||Flag(15)||entities[364].kind!="InteractiveScriptedBehaviour"||
           owners[364].groups.empty()||!Start(364,0))return false;
        Drain();
        Voice(364);
        return Flag(15);
    }
    bool CrewAction(unsigned owner,unsigned group){
        if(!ready||outcome!=Outcome::Running||owner>=entities.size()||group>=owners[owner].groups.size())return false;
        const auto& kind=entities[owner].kind;
        if(kind!="FiremanFirescape_2_01"&&kind!="InteractiveScriptedBehaviour"&&kind!="ScriptedBehaviour")return false;
        if(tasks[owner].script>=0||!Start(owner,int(group)))return false;
        Drain();
        return true;
    }
    void Quench(unsigned id){
        if(Active(id)&&entities[id].kind=="FXFire"){CueAt(FireOut,entities[id].position);Retire(id,false);}
    }
    bool Remove(unsigned i){
        if(!Active(i)||outcome!=Outcome::Running)return false;
        Retire(i,true);
        Drain();
        return true;
    }

    bool Load(std::istream& in,unsigned starts){
        *this=Events{};
        if(!starts||starts>128||!in)return false;
        auto first=in.tellg();
        in.seekg(0,std::ios::end);
        auto bytes=in.tellg()-first;
        if(first<0||bytes<36||bytes>1024*1024)return false;
        in.seekg(first);
        std::vector<char> data(static_cast<size_t>(bytes));
        if(!in.read(data.data(),bytes)||std::memcmp(data.data(),"RCEVENT1",8))return false;
        try{
            Events next;
            Reader r{data.data()+8,data.data()+data.size()};
            next.Decode(r,starts);
            if(r.p!=r.end)return false;
            next.initialized=true;
            *this=std::move(next);
            Reset(0);
            return initialized;
        }catch(const Invalid&){return false;}
    }

    void Reset(unsigned start){
        if(!initialized)return;
        if(points.empty())start=0;
        if(start>=points.size()&&!points.empty())return;
        if(start!=checkpoint)saved.assign(flags.size(),0);
        flags=saved;
        outcome=Outcome::Running;
        message.clear();previousMessage.clear();messageTime=previousTime=0;countdown=-1;
        messageIcon=previousIcon=-1;thermal=false;visor=0;
        for(auto& p:props){p.current=-1;p.remaining=0;p.used=0;}
        for(auto& lamp:lamps)for(auto& f:lamp.fittings){f.state=f.initial;f.brokenAt=0;}
        checkpoint=start;
        ready=false;
        seed=1;
        pending.clear();
        cues.clear();
        tasks.assign(owners.size(),Task{});
        for(auto& z:zones){z.enabled=true;z.inside=z.fired=false;}
        for(unsigned i=0;i<owners.size();++i){
            for(auto& c:owners[i].conditions)c.used=false;
            if(i<entities.size()&&(entities[i].bits&1))Activate(i,-1);
        }
        phase=points.empty()?4:0;
        delay=0;
        Drain();
        Startup(0);
    }

    void Step(float dt,Vec feet,float height=176){
        if(!initialized||outcome!=Outcome::Running||!std::isfinite(dt)||dt<0||!Valid(feet)||!(height>0&&height<=176))return;
        // October rotates the visor 90 degrees at 180 degrees per second.
        if(!may)visor=std::clamp(visor+(thermal?2:-2)*dt,0.f,1.f);
        if(messageTime>0&&(messageTime-=dt)<=0){message.clear();messageTime=0;messageIcon=-1;}
        if(previousTime>0&&(previousTime-=dt)<=0){previousMessage.clear();previousTime=0;previousIcon=-1;}
        if(countdown>0&&(countdown-=dt)<0)countdown=0;
        for(unsigned i=0;i<tasks.size();++i){
            Task& t=tasks[i];
            if(t.active)t.age+=dt;
            if(t.wait>0){
                t.wait-=dt;
                if(t.wait<=0)Queue(i);
            }
        }
        Drain();
        Animate(dt);
        Drain();
        if(!ready)Startup(dt);
        if(!ready)return;
        Vec center{feet.x,feet.y+height*.5f,feet.z};
        for(unsigned n:liveZones){
            Zone& z=zones[n];
            if(!z.enabled||(z.once&&z.fired&&!z.inside))continue;
            unsigned id=unsigned(entities.size())+n;
            bool now=Contains(z,center,height*.5f);
            if(now!=z.inside){
                int event=now?z.enter:z.exit;
                if((event<0&&!now)||Start(id,event)){
                    z.inside=now;
                    if(now)z.fired=true;
                }
            }
        }
        Drain();
        for(unsigned i:rescues)
            if(Active(i)&&links[i].gate>=0&&Flag(links[i].gate))tasks[i].unlocked=true;
        for(unsigned i:conditional){
            if(i<entities.size()?!Active(i):!zones[i-entities.size()].enabled)continue;
            Check(i);
        }
        Drain();
        UpdateLights();
    }
private:
    void UpdateLights(){
        // 0x213a08: first matching action wins. 0x443c38 tests fitting
        // positions inside center +/- extents, independent of light radius.
        for(const auto& c:lightControllers){
            if(!Active(c.id))continue;
            unsigned action=0;
            for(;action<3;++action){
                const unsigned link=unsigned(c.data[action+3]);
                if(link&&Flag(link-1))break;
            }
            if(action==3)continue;
            const auto center=entities[c.id].position;
            for(auto& lamp:lamps)for(auto& f:lamp.fittings){
                if(f.state==2||!Active(f.id))continue;
                const auto p=entities[f.id].position;
                if(std::abs(p.x-center.x)>c.data[0]||std::abs(p.y-center.y)>c.data[1]||
                   std::abs(p.z-center.z)>c.data[2])continue;
                f.state=action;
                if(action==2)f.brokenAt=Age(f.id);
            }
        }
    }
    struct Invalid {};
    struct Reader {
        const char *p,*end;
        void Require(bool ok){if(!ok)throw Invalid{};}
        template<typename T> T Get(){
            T v;
            Require(size_t(end-p)>=sizeof(v));
            std::memcpy(&v,p,sizeof(v));p+=sizeof(v);
            return v;
        }
        unsigned Count(unsigned limit){
            unsigned n=Get<uint32_t>();Require(n<=limit);return n;
        }
        int Index(size_t n){
            int i=Get<int32_t>();Require(i>=-1&&(i<0||size_t(i)<n));return i;
        }
        std::string Text(){
            unsigned n=Count(256);
            Require(size_t(end-p)>=n);
            for(unsigned i=0;i<n;++i)Require(static_cast<unsigned char>(p[i])>=32);
            std::string v(p,n);p+=n;return v;
        }
    };
    struct Command { unsigned op;int index=-1;float seconds=0; };
    struct Choice { int script,lo,hi; };
    struct Group { int priority;std::vector<Choice> choices; };
    struct Condition {
        std::vector<std::pair<unsigned,bool>> tests;
        Group group;
        bool repeat=false,used=false;
    };
    struct Owner {
        std::vector<std::vector<Command>> scripts;
        std::vector<Group> groups;
        std::vector<Condition> conditions;
    };
    struct Task {
        bool active=false,used=false,queued=false,startedWave=false;
        bool defeated=false,unlocked=false,begun=false;
        int priority=-1,script=-1,condition=-1,follow=-1,parent=-1;
        unsigned cursor=0,children=0;
        float wait=0,age=0;
    };
    struct Link {unsigned mode=0;int gate=-1,guard=-1,owner=-1,first=-1,second=-1;};
    struct Clip {float duration;int first,second,begin,end;};
    struct Prop {
        unsigned id=0,used=0;
        int current=-1;
        float remaining=0;
        std::vector<Clip> clips;
    };
    std::vector<Prop> props;
    std::vector<Link> links;
    std::vector<unsigned> rescues;
    int hot=-1,clear=-1;
    struct Box {Vec lo,hi;};
    struct Zone {
        std::vector<Box> boxes;
        std::vector<unsigned> subjects;
        bool player=false,once=false,all=false,enabled=true,inside=false,fired=false;
        int initial=-1,enter=-1,exit=-1;
    };
    std::vector<Owner> owners;
    std::vector<Task> tasks;
    std::vector<Zone> zones;
    std::vector<unsigned> points,pending,conditional,liveZones;
    std::vector<unsigned char> flags,saved;
    int player=-1,phase=0;
    uint32_t seed=1;
    float delay=0;

    static bool Valid(Vec v){
        return std::fabs(v.x)<=1e6f&&std::fabs(v.y)<=1e6f&&std::fabs(v.z)<=1e6f;
    }
    void Programs(Reader& r,unsigned i){
        Owner& o=owners[i];
        o.scripts.resize(r.Count(64));
        o.groups.resize(r.Count(64));
        o.conditions.resize(r.Count(64));
        if(!o.conditions.empty())conditional.push_back(i);
        for(auto& s:o.scripts){
            s.resize(r.Count(4096));
            for(auto& cmd:s){
                cmd.op=r.Count(57);
                switch(cmd.op){
                    case 5:cmd.index=r.Index(o.scripts.size());break;
                    case 6:case 21:
                        cmd.seconds=r.Get<float>();r.Require(std::fabs(cmd.seconds)<=3600);break;
                    case 10:case 11:cmd.index=r.Index(flags.size());break;
                    case 16:case 17:case 22:cmd.index=r.Index(entities.size());break;
                    case 18:case 19:r.Require(r.Get<int32_t>()==-1);break;
                    case 25:case 26:case 46:case 57:
                        cmd.index=r.Get<int32_t>();r.Require(cmd.index>0);break;
                    case 52:case 53:cmd.index=r.Index(zones.size());break;
                    default:throw Invalid{};
                }
            }
        }
        auto group=[&](Group& g){
            g.priority=int(r.Count(1024));
            g.choices.resize(r.Count(64));
            r.Require(!g.choices.empty());
            for(auto& c:g.choices){
                c.script=r.Index(o.scripts.size());c.lo=int(r.Count(99));c.hi=int(r.Count(99));
                r.Require(c.lo<=c.hi);
            }
        };
        for(auto& g:o.groups)group(g);
        for(auto& c:o.conditions){
            c.repeat=r.Count(1)!=0;
            c.tests.resize(r.Count(1024));
            for(auto& t:c.tests){
                t.first=r.Count(1024);r.Require(t.first<flags.size());t.second=r.Count(1)!=0;
            }
            group(c.group);
        }
    }
    void Decode(Reader& r,unsigned starts){
        unsigned rev=r.Count(11);r.Require(rev==9||rev==11);may=rev==9;
        flags.resize(r.Count(1024));saved=flags;
        unsigned ne=r.Count(4096),nz=r.Count(4096);
        r.Require(ne>0);
        entities.resize(ne);zones.resize(nz);owners.resize(ne+nz);
        points.resize(r.Count(128));
        r.Require(points.empty()||points.size()==starts);
        for(int i=0;i<2;++i){
            const float value=r.Get<float>();
            r.Require(value>0&&value<=20);
        }
        for(unsigned& id:points)id=r.Count(ne-1);
        for(unsigned i=0;i<ne;++i){
            Entity& e=entities[i];
            e.bits=r.Count(15);e.hostile=(e.bits&2)!=0;e.item=r.Count(0x8ff);
            for(auto& f:e.matrix){f=r.Get<float>();r.Require(std::fabs(f)<=1e6f);}
            auto& m=e.matrix;
            e.position={m[12],m[13],m[14]};e.forward={m[8],m[9],m[10]};
            int* fields[]={&e.create,&e.finish,&e.begin,&e.operate,&e.destroy,&e.restart,&e.post};
            for(auto f:fields)*f=r.Index(64);
            e.kind=r.Text();e.name=r.Text();e.asset=r.Text();e.role=r.Text();
            if(e.kind=="ScreenMessage"){
                const unsigned icon=e.item>>8,seconds=e.item&255;
                // Earlier May imports left the whole card empty, and earlier
                // October imports encoded duration only (no portrait).
                if(may&&!e.item)r.Require(e.role.empty());
                else{
                    r.Require(!e.role.empty()&&seconds>0&&seconds<=60);
                    if(may)r.Require(seconds==8&&(icon==1||icon==3||icon==6));
                    else r.Require(icon==0||icon==2||icon==6||icon==7);
                }
            }else r.Require(e.item<=255);
            if(e.kind=="SimpleCutscene")r.Require(e.item<=flags.size());
            if(e.kind=="Mainplayer"||e.kind=="MainPlayerLeader"||e.kind=="DeathMatchMultiMainPlayer"){
                r.Require(player<0);player=int(i);
            }
            Programs(r,i);
            for(auto f:fields)r.Require(*f<int(owners[i].groups.size()));
        }
        for(unsigned id:points)r.Require(entities[id].kind=="RestartPoint");
        for(unsigned n=0;n<nz;++n){
            Zone& z=zones[n];unsigned kind=r.Count(37);
            if(!kind)continue;
            r.Require(kind==17||kind==37);
            z.player=kind==37;z.once=r.Count(1)!=0;z.all=r.Count(1)!=0;
            z.boxes.resize(r.Count(64));z.subjects.resize(r.Count(1024));
            unsigned events=r.Count(64);
            r.Require(!z.boxes.empty());
            for(auto& b:z.boxes){
                b.lo=r.Get<Vec>();b.hi=r.Get<Vec>();
                r.Require(Valid(b.lo)&&Valid(b.hi)&&b.lo.x<=b.hi.x&&b.lo.y<=b.hi.y&&b.lo.z<=b.hi.z);
            }
            for(auto& id:z.subjects)id=r.Count(ne-1);
            for(unsigned j=0;j<events;++j){
                int type=r.Index(3),group=r.Index(64);
                if(type==0)z.initial=group;
                if(type==1)z.enter=group;
                if(type==2)z.exit=group;
            }
            Programs(r,ne+n);
            for(int g:{z.initial,z.enter,z.exit})r.Require(g<int(owners[ne+n].groups.size()));
            if(z.initial>=0||z.enter>=0||z.exit>=0)liveZones.push_back(n);
        }
        links.resize(ne);
        if(r.p==r.end)return; // Initial RCEVENT1 sidecars had no action links.
        r.Require(r.end-r.p>=8&&!std::memcmp(r.p,"RCOPS001",8));r.p+=8;
        rescues.resize(r.Count(ne));props.resize(r.Count(ne));
        bool area=r.Count(1)!=0;
        for(auto& id:rescues){
            id=r.Count(ne-1);
            Link& link=links[id];
            r.Require(entities[id].kind=="Character"&&!link.mode&&!entities[id].hostile);
            link.mode=r.Count(2);r.Require(link.mode!=0);
            link.gate=r.Index(flags.size());link.guard=r.Index(ne);link.owner=r.Index(ne);
            if(link.guard>=0)r.Require(entities[link.guard].hostile);
            if(link.owner>=0)r.Require(entities[link.owner].kind=="InteractiveScriptedBehaviour"||
                                      entities[link.owner].kind=="ScriptedBehaviour");
            size_t count=link.owner<0?0:owners[link.owner].groups.size();
            link.first=r.Index(count);link.second=r.Index(count);
            r.Require(link.first>=0||link.second<0);
        }
        for(auto& p:props){
            p.id=r.Count(ne-1);r.Require(entities[p.id].kind=="AnimatingProp");
            p.clips.resize(r.Count(8));
            for(auto& c:p.clips){
                c.duration=r.Get<float>();r.Require(c.duration>0&&c.duration<=60);
                c.first=r.Index(flags.size());c.second=r.Index(flags.size());r.Require(c.first>=0);
                c.begin=r.Index(owners[p.id].groups.size());c.end=r.Index(owners[p.id].groups.size());
            }
        }
        if(area){
            landingZone=int(r.Count(ne-1));r.Require(entities[landingZone].kind=="AreaOnFire");
            landingSize=r.Get<Vec>();r.Require(Valid(landingSize)&&landingSize.x>0&&landingSize.y>0&&landingSize.z>0);
            hot=r.Index(flags.size());clear=r.Index(flags.size());r.Require(hot>=0&&clear>=0&&hot!=clear);
        }
        if(r.p==r.end)return;
        r.Require(r.end-r.p>=8&&!std::memcmp(r.p,"RCFIRE01",8));r.p+=8;
        for(unsigned n=r.Count(ne);n;--n){
            auto& fire=entities[r.Count(ne-1)];
            r.Require(fire.kind=="FXFire"&&!fire.fireSize.x);
            fire.fireSize=r.Get<Vec>();
            for(float v:{fire.fireSize.x,fire.fireSize.y,fire.fireSize.z})r.Require(v>0&&v<=2000);
        }
        if(r.p==r.end)return;
        r.Require(r.end-r.p>=8&&!std::memcmp(r.p,"RCVFX001",8));r.p+=8;
        std::vector<bool> used(ne+unsigned(-Last));
        unsigned instances=0;
        emitters.resize(r.Count(256));
        for(auto& fx:emitters){
            fx.id=r.Get<int>();fx.additive=r.Count(2);
            r.Require(fx.id>=Last&&fx.id<int(ne)&&!used[fx.id-Last]);
            used[fx.id-Last]=true;
            r.Require(fx.id<0||entities[fx.id].kind=="ParticleSystem");
            auto& p=fx.data;
            p=r.Get<std::array<float,32>>();
            for(float v:p)r.Require(std::fabs(v)<=1e5f);
            r.Require(p[3]>0&&p[3]<=60&&p[11]>=0&&p[24]!=0&&std::abs(p[24])<=4096&&p[25]>=0);
            instances+=unsigned(std::ceil(p[24]<0?-p[24]:p[24]*p[3]));
            r.Require(instances<=32768);
            for(int j=28;j<32;++j)r.Require(p[j]==std::floor(p[j])&&p[j]>=(j<30?0:1));
            r.Require(p[28]+p[30]<=2048&&p[29]+p[31]<=8192);
        }
        std::vector<Volume> fittings;
        for(unsigned count=r.Count(ne);count;--count){
            Volume v{};
            v.id=r.Count(ne-1);
            r.Require(!used[v.id+unsigned(-Last)]);used[v.id+unsigned(-Last)]=true;
            const auto& kind=entities[v.id].kind;
            v.data=r.Get<std::array<float,6>>();
            for(float f:v.data)r.Require(f>=0&&f<=1e5f);
            const auto& d=v.data;
            if(kind=="LightFittingOmniLight"){
                r.Require(d[0]<=1&&d[1]<=1&&d[2]<=1&&d[3]<=4&&d[4]<=d[5]&&d[5]>0&&d[5]<=5000);
                lamps.push_back({v,{}});continue;
            }
            if(kind=="LightFitting"){
                r.Require(d[0]<ne&&std::floor(d[0])==d[0]&&entities[unsigned(d[0])].kind=="LightFittingOmniLight");
                r.Require(d[1]<=4&&d[1]==std::floor(d[1])&&d[2]>=.001f&&d[2]<=10&&d[3]<=4&&
                          d[4]<=2&&d[4]==std::floor(d[4]));
                fittings.push_back(v);continue;
            }
            if(kind=="LightFittingController"){
                for(int j=0;j<3;++j)r.Require(d[j]>0&&d[j+3]<=flags.size()&&d[j+3]==std::floor(d[j+3]));
                lightControllers.push_back(v);continue;
            }
            if(kind=="CameraVibrate"||kind=="CameraPush"){
                r.Require(d[0]<=5&&d[1]<=30&&d[2]<d[3]&&d[4]<=2&&d[5]<=2);
                shakes.push_back(v);continue;
            }
            r.Require((kind=="FogController"&&v.data[1]>v.data[0]&&v.data[2]<=1)||
                      (kind=="SmokeRoom"&&d[0]>0&&d[1]>0&&d[2]>0&&d[4]<=2&&(d[5]==0||d[5]==1))||
                      (kind=="FireJet"&&v.data[0]<=5000&&v.data[1]<=500)||
                      (kind=="Explosion"&&v.data[0]<=10));
            volumes.push_back(v);
        }
        for(const auto& f:fittings){
            auto it=std::find_if(lamps.begin(),lamps.end(),[&](const auto& l){return l.source.id==unsigned(f.data[0]);});
            r.Require(it!=lamps.end());
            const unsigned initial=unsigned(f.data[4]);
            it->fittings.push_back({f.id,unsigned(f.data[1]),initial,initial,f.data[2]});
        }
        if(may){
            // Nine May globe lights have three copies apiece. Only one
            // copy links to the fitting. Keep that one, including on reimport.
            for(const auto& fit:lamps)if(!fit.fittings.empty()){
                const auto& src=entities[fit.source.id];
                for(auto& copy:lamps)if(copy.fittings.empty()&&copy.source.id<ne){
                    const auto& e=entities[copy.source.id];
                    if(src.name==e.name&&src.bits==e.bits&&fit.source.data==copy.source.data&&
                       src.position.x==e.position.x&&src.position.y==e.position.y&&src.position.z==e.position.z)
                        copy.source.id=ne;
                }
            }
            lamps.erase(std::remove_if(lamps.begin(),lamps.end(),[&](const auto& l){return l.source.id==ne;}),lamps.end());
        }
        if(r.p!=r.end){
            r.Require(r.end-r.p>=12&&!std::memcmp(r.p,"RCMAT001",8));r.p+=8;
            const unsigned count=r.Count(65536);
            r.Require(count&&r.end-r.p==count);
            surfaces.assign(r.p,r.end);r.p=r.end;
        }
    }
    void Animate(float dt){
        for(auto& p:props){
            if(!Active(p.id)){p.used=0;p.current=-1;continue;}
            if(p.current>=0){
                p.remaining-=dt;
                if(p.remaining<=0){
                    Start(p.id,p.clips[p.current].end);
                    p.current=-1;
                }
                continue;
            }
            for(unsigned j=0;j<p.clips.size();++j){
                const auto& c=p.clips[j];
                bool on=Flag(c.first)&&(c.second<0||Flag(c.second));
                if(!on){p.used&=~(1u<<j);continue;}
                if((p.used>>j)&1)continue;
                p.used|=1u<<j;
                p.current=int(j);p.remaining=c.duration;
                Start(p.id,c.begin);
                break;
            }
        }
    }
    bool Contains(const Zone& z,Vec center,float half) const {
        auto inside=[&](Vec p,float halfHeight=0.f){
            for(const Box& b:z.boxes)
                if(p.x>=b.lo.x&&p.x<=b.hi.x&&p.y+halfHeight>=b.lo.y&&p.y-halfHeight<=b.hi.y&&p.z>=b.lo.z&&p.z<=b.hi.z)
                    return true;
            return false;
        };
        // Elevated exits (notably 12-01) overlap the player's upper body
        // while their lower edge is above the standing center.
        if(z.player)return inside(center,half);
        for(unsigned i:z.subjects){
            const Entity& e=entities[i];
            Vec p=e.position;
            if(e.kind=="Character")p.y+=88;
            // A carried civilian must overlap the rescue area at the actual
            // floor. May's stair exit ends only 33 cm above the landing.
            bool assisted=links[i].mode&&tasks[i].used;
            bool hit=Active(i)&&(int(i)==player?inside(center,half):inside(p,assisted?88.f:0.f));
            if(hit!=z.all)return hit;
        }
        return z.all&&!z.subjects.empty();
    }
    void Queue(unsigned i){
        if(!tasks[i].queued){tasks[i].queued=true;pending.push_back(i);}
    }
    bool Select(unsigned i,const Group& g,int cond){
        Task& t=tasks[i];
        if(g.priority<t.priority)return false;
        int script=g.choices.front().script;
        if(g.choices.size()>1){
            // Match native/mission_event.c's strict intervals and row-0 fallback.
            seed=seed*214013u+2531011u;
            int draw=int((seed>>16)&32767)%100;
            for(auto c:g.choices)if(c.lo<draw&&draw<c.hi){script=c.script;break;}
        }
        if(script<0)return false;
        t.script=script;t.cursor=0;t.wait=0;t.condition=cond;t.priority=g.priority;t.follow=-1;
        Queue(i);
        return true;
    }
    bool Start(unsigned i,int group){
        return group>=0&&Select(i,owners[i].groups[group],-1);
    }
    void Check(unsigned i){
        Task& t=tasks[i];
        if(t.script>=0&&t.condition<0)return;
        auto& list=owners[i].conditions;
        auto matches=[&](const Condition& c){
            for(auto f:c.tests)if(Flag(f.first)!=f.second)return false;
            return !c.tests.empty();
        };
        if(t.condition>=0&&!matches(list[t.condition])){
            t.condition=t.script=t.priority=-1;t.wait=0;
        }
        for(int j=0;j<int(list.size());++j){
            Condition& c=list[j];
            if(j!=t.condition&&(c.repeat||!c.used)&&matches(c)&&Select(i,c.group,j))c.used=true;
        }
    }
    void Activate(unsigned i,int source){
        Task& t=tasks[i];
        Entity& e=entities[i];
        if(e.kind=="ScreenMessage"){
            // The original constructor creates a transient HUD element.
            // It must not keep the entity alive across later activations.
            if(source>=0&&e.item){
                if(messageTime>0&&message!=e.role){
                    previousMessage=message;previousIcon=messageIcon;
                    previousTime=std::min(2.f,messageTime);
                }
                message=e.role;messageTime=float(e.item&255);messageIcon=int(e.item>>8);
            }
            return;
        }
        if(t.active)return;
        t=Task{};t.active=true;
        e.position={e.matrix[12],e.matrix[13],e.matrix[14]};
        if(e.kind=="Explosion"&&source>=0)CueAt(0x60000000u+i,e.position);
        if(e.kind=="ScriptController"&&e.item)countdown=float(e.item);
        if(source>=0&&size_t(source)<entities.size()&&e.kind=="Character"&&
           entities[source].kind==(e.hostile?"WaveController":"FriendlyWaveController")){
            t.parent=source;tasks[source].startedWave=true;++tasks[source].children;
        }
        for(auto& c:owners[i].conditions)c.used=false;
        Start(i,e.create);
    }
    void FinishWave(unsigned i){
        Task& t=tasks[i];
        if(t.active&&t.startedWave&&!t.children&&t.script<0){
            t.startedWave=false;
            Start(i,entities[i].finish);
        }
    }
    void Retire(unsigned i,bool killed){
        if(!Active(i))return;
        Task& t=tasks[i];
        if(t.parent>=0){
            unsigned parent=unsigned(t.parent);
            Task& p=tasks[parent];
            if(p.children)--p.children;
            if(!killed)p.startedWave=false;
            else FinishWave(parent);
        }
        if(entities[i].kind=="ScriptController"&&entities[i].item)countdown=-1;
        t=Task{};t.defeated=killed;
        if(killed)Start(i,entities[i].destroy);
    }
    void Dispatch(unsigned i){
        if(!Active(i)||tasks[i].used)return;
        const Entity& e=entities[i];
        if(e.kind=="RestartPoint"){
            if(!ready)return;
            for(unsigned j=checkpoint+1;j<points.size();++j)if(points[j]==i){
                checkpoint=j;saved=flags;
                break;
            }
        }else if(e.kind!="GenericButton"&&e.kind!="ButtonProp"&&e.kind!="GenericDoor")return;
        tasks[i].used=true;
        if(!tasks[i].begun&&Start(i,e.begin))tasks[i].follow=e.operate;
        else Start(i,e.operate);
    }
    void Drain(){
        if(outcome!=Outcome::Running){pending.clear();return;}
        // No recursive actor calls. An authored loop cannot stall the render thread.
        unsigned budget=8192;
        for(size_t p=0;p<pending.size();++p){
            unsigned i=pending[p];
            Task& t=tasks[i];t.queued=false;
            while(t.script>=0&&t.wait<=0){
                if(!budget--){initialized=ready=false;pending.clear();return;}
                const auto& script=owners[i].scripts[t.script];
                if(t.cursor==script.size()){
                    t.script=t.priority=t.condition=-1;
                    if(t.follow>=0)Start(i,t.follow);
                    else if(i<entities.size())FinishWave(i);
                    break;
                }
                Command cmd=script[t.cursor++];
                if(cmd.op==18||cmd.op==19){
                    outcome=cmd.op==18?Outcome::Complete:Outcome::Failed;
                    pending.clear();
                    return;
                }
                if(cmd.op==6||cmd.op==21){t.wait=cmd.seconds;continue;}
                if(cmd.index<0)continue;
                unsigned arg=unsigned(cmd.index);
                switch(cmd.op){
                    case 5:t.script=cmd.index;t.cursor=0;break;
                    case 10:case 11:
                        flags[arg]=cmd.op==10;
                        if(!ThermalAvailable())thermal=false;
                        break;
                    case 16:Dispatch(arg);break;
                    case 17:Retire(arg,false);break;
                    case 22:Activate(arg,int(i));break;
                    case 25:case 26:case 46:case 57:
                        Cue(arg);
                        break;
                    case 52:case 53:zones[arg].enabled=cmd.op==52;break;
                }
            }
        }
        pending.clear();
    }
    void Startup(float dt){
        // native/checkpoint.c runs operated, restart and a 250 ms barrier,
        // then starts post-restart. Player boxes wait for a live player.
        if(!points.empty()){
            unsigned i=points[checkpoint];
            const Entity& e=entities[i];
            while(phase<4&&tasks[i].script<0&&initialized){
                if(phase==2){
                    delay-=dt;
                    if(delay>0)return;
                }else{
                    Start(i,phase==0?e.operate:phase==1?e.restart:e.post);
                    Drain();
                }
                if(++phase==2)delay=.25f;
            }
        }
        if(phase==4&&initialized&&(player<0||Active(unsigned(player)))){
            ready=true;
            for(unsigned n:liveZones)if(zones[n].enabled)
                Start(unsigned(entities.size())+n,zones[n].initial);
            Drain();
        }
    }
};
}
