#ifdef NDEBUG
#undef NDEBUG
#endif
#include "xbe_roll_call_ai.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace roll_call;

struct Actor {
    Walker walker;
    AI::State brain;
    float yaw=0,stride=0,motion=0,attack=.7f,stun=0,hit=0;
};

static std::string fixture(int command=0,int arg=0){
    std::string data="ROLLCAI1";
    auto put=[&](auto value){data.append(reinterpret_cast<const char*>(&value),4);};
    put(1);put(2);put(1);
    for(int i=0;i<2;++i){
        put(225.f);put(0.f);put(i?-85.f:85.f);put(1);put(1-i);
    }
    put(int(command!=0));
    if(command){put(command);put(arg);}
    return data;
}

static bool load(AI& ai,Events& events,const std::string& data){
    std::istringstream input(data);
    return ai.Load(input,events);
}

// A friendly, an enemy, a door, and the point/prop pair for a canister.
static void encounters(const std::vector<Triangle>& floor){
    Events events;
    std::string raw="RCEVENT1";
    auto add=[&](auto value){raw.append(reinterpret_cast<const char*>(&value),4);};
    auto text=[&](const std::string& s){add(unsigned(s.size()));raw+=s;};
    add(11);add(1);add(5);add(0);add(0);add(4.f);add(4.55f);
    for(std::string kind:{"Character","Character","BreakableProp","GasCanisterPoint","GasCanister"}){
        add(1);add(0);
        for(int i=0;i<16;++i)add(i%5==0?1.f:0.f);
        for(int i=0;i<7;++i)add(-1);
        text(kind);text("");text("");text("");
        add(0);add(0);add(0);
    }
    std::istringstream stream(raw);
    assert(events.Load(stream,1));
    auto& e=events.entities[0];
    auto& other=events.entities[1];
    AI ai;
    Actor a;
    Player p;
    auto command=[&](int op,int arg){
        raw="ROLLCAI1";
        add(5);add(0);add(1);add(1);add(op);add(arg);
        for(int i=1;i<5;++i)add(0);
        a=Actor{};
        e.position={};
        a.walker.Reset(e.position,floor);
        p.Reset(false);
        return load(ai,events,raw);
    };
    Vec player={0,0,650};
    auto step=[&](){ai.Step(0,a,events,p,.05f,player,player+Vec{0,170,0},{0,0,-1},floor);};
    e.hostile=true;e.role="SaintsProphetBehaviour";
    events.entities[2].position={280,0,0};
    assert(!command(14,1));
    assert(command(14,2));
    for(int i=0;i<60&&a.brain.breach<0;++i)step();
    assert(a.brain.breach==2&&e.position.x>150&&p.health==100);
    assert(events.Remove(2));step();
    assert(a.brain.breach==-1&&a.brain.order==1);
    e.role="BangerHostageTaker";
    other.position={0,0,290};
    assert(command(15,1));
    for(int i=0;i<90;++i)step();
    assert(Length(e.position-other.position)<=92&&other.position.z==290&&p.health==100);
    e.role="BurnersBruteBehaviour";
    assert(command(16,0));
    for(int i=0;i<60;++i)step();
    assert(e.position.z==0);
    a.hit=.1f;step();
    assert(a.brain.order==1&&e.position.z>0);
    assert(command(17,0));step();assert(a.brain.retire);
    assert(!command(18,4));
    events.entities[3].position={300,0,0};
    events.entities[4].position={540,140,0};
    assert(command(18,(3<<16)|4));
    for(int i=0;i<60&&a.brain.breach<0;++i)step();
    assert(e.position.x>=195&&a.brain.breach==4&&a.brain.barrel==-2&&a.brain.action==4);
    step();assert(a.brain.breach==-1&&a.brain.barrel==-1&&!a.brain.action);
    events.entities[3].kind="DummyTarget";
    assert(!command(31,3|(100<<12)));
    assert(!command(31,4|(100<<12)|(300<<22)));
    assert(command(31,3|(100<<12)|(300<<22)));
    a.attack=0;step();
    assert(a.brain.barrel==3&&a.brain.action==4&&a.attack>=1&&a.attack<=3);
    step();assert(!a.brain.action&&a.brain.barrel==-1);
    // A car, a window decoy and the crane share this order. Attack the
    // marker to the right, not the player standing directly in front.
    assert(command(21,3));
    for(int frame=0;frame<90&&!a.brain.action;++frame)step();
    assert(a.brain.action==3&&e.position.x>155&&a.brain.strike==-1&&p.health==100);
    e.role="BurnersBlazerBehaviour";
    assert(command(21,3));a.attack=0;step();
    assert(a.brain.action==4&&a.brain.barrel==3&&e.position.x==0&&p.health==100);
    e.role="BurnersBangerBehaviour";
    assert(command(21,3));a.attack=0;step();
    assert(a.brain.action==1&&a.yaw>1.5f&&a.brain.strike==-1&&p.health==100);
    a.hit=.1f;a.attack=0;step();
    assert(a.brain.order==1&&p.health<100);
    e.role="BurnersBruteBehaviour";
    other.position={1900,0,0};
    assert(command(4,1));step();
    assert(e.position.x>0&&p.health==100);
    other.position={0,0,290};
    assert(!command(19,0));
    e.hostile=false;e.role="Medic";
    assert(!command(21,3));
    assert(command(19,0));p.health=30;step();assert(p.health==30);
    player.z=155;step();assert(p.health==100&&a.brain.action==6);
    p.health=70;step();assert(p.health==70&&!a.brain.action);
    e.role="Cop";other.hostile=true;other.role="BangerHostageTaker";
    assert(command(20,0));a.attack=0;step();assert(a.brain.strike==-1&&!a.brain.action);
    other.role="BurnersBruteBehaviour";a.attack=0;step();assert(a.brain.strike==1&&a.brain.action==1);
    assert(command(30,1|(180<<16)));a.yaw=-.6f;
    step();assert(a.yaw>-.6f&&a.yaw<0);
    for(int f=0;f<5;++f)step();
    assert(a.yaw==0&&a.brain.order==1);
    // The May fireman's approach line needs both range and facing.
    events.entities[3].kind="FiremanFirescape_2_01";
    e.role="FiremanBehaviour";
    assert(!command(27,3));
    events.may=true;
    assert(!command(27,4)&&command(27,3));
    events.cues.clear();
    player.z=320;step();step();
    assert(events.cues.empty());
    player.z=-150;step();
    assert(events.cues.empty());
    player.z=150;step();step();
    assert(events.cues.size()==1&&events.cues[0].id==0x40000003u);
    std::puts("PASS hotel breach, hostage guard, damage branch, scripted death, gas, medic and cop");
}

int main(int argc,char** argv){
    Events events;
    events.entities.resize(1);
    auto& e=events.entities[0];
    e.kind="Character";
    e.hostile=true;
    e.role="BurnersBruteBehaviour";
    AI ai;
    for(auto data:{fixture(1,2),fixture(3,1),fixture(4,1),fixture(5,1),fixture(8),
                   fixture(9),fixture(9,60001),fixture(29,0),fixture(30,(140<<16)|1),
                   fixture(29,361<<16),fixture(32,0),fixture().substr(0,30),fixture()+"x"})
        assert(!load(ai,events,data));
    assert(load(ai,events,fixture()));
    std::vector<Triangle> faces={{{-2000,0,-2000},{-2000,0,2000},{2000,0,2000}},
                                {{-2000,0,-2000},{2000,0,2000},{2000,0,-2000}},
                                {{-120,0,0},{120,0,0},{120,300,0}},
                                {{-120,0,0},{120,300,0},{-120,300,0}}};
    Actor a;
    Player p;
    auto reset=[&](){
        a=Actor{};
        p.Reset(false);
        e.position={0,0,250};
        a.walker.Reset(e.position,faces);
    };
    Vec feet={0,0,-250};
    auto step=[&](){ai.Step(0,a,events,p,1.f/60,feet,feet+Vec{0,170,0},{0,0,1},faces);};
    reset();
    bool around=false;
    for(int frame=0;frame<420;++frame){
        step();
        if(e.position.z>0)assert(p.health==100);
        if(std::abs(e.position.z)<5){assert(e.position.x>145);around=true;}
    }
    assert(around&&p.health<100);
    assert(load(ai,events,fixture(9,5000)));
    reset();
    for(int frame=0;frame<299;++frame)step();
    assert(a.brain.order==0&&e.position.z==250);
    step();step();
    assert(a.brain.order==1);
    for(auto data:{fixture(3,0),fixture(5)}){
        assert(load(ai,events,data));
        reset();
        for(int frame=0;frame<180;++frame)step();
        assert(e.position.z==250&&p.health==100);
    }
    assert(load(ai,events,fixture()));
    reset();
    e.role="BangerHostageTaker";
    for(int frame=0;frame<180;++frame)step();
    assert(e.position.z==250&&p.health==100);
    e.hostile=false;
    for(int frame=0;frame<300;++frame)ai.Follow(0,a,events,1.f/60,feet,faces);
    assert(Length(feet-e.position)<70);
    e.hostile=true;
    e.role="BurnersBangerBehaviour";
    reset();
    faces.resize(2);
    step();
    faces.push_back({{-120,0,0},{120,0,0},{120,300,0}});
    faces.push_back({{-120,0,0},{120,300,0},{-120,300,0}});
    a.attack=0;
    step();
    assert(p.health==100&&!a.brain.action);
    faces.resize(2);
    reset();
    a.attack=0;step();assert(a.brain.action==1);
    step();assert(!a.brain.action);
    for(int frame=0;frame<100;++frame)step();
    assert(p.health<100&&e.position.z==250);
    reset();
    assert(load(ai,events,fixture(29,140<<16)));
    step();assert(a.yaw>.04f&&a.yaw<.045f&&a.brain.order==0);
    events.may=true;
    assert(!load(ai,events,fixture(32,3<<16)));
    for(int clip=0;clip<3;++clip){
        reset();
        e.matrix[14]=250;
        assert(load(ai,events,fixture(32,clip<<16)));
        const int frames=clip==0?200:clip==1?170:166;
        for(int frame=0;frame<frames-1;++frame){
            step();
            assert(a.brain.vault>0&&a.brain.vault<1&&a.brain.order==0);
            if(frame==frames/9)assert(e.position.y>300);
        }
        step();step();
        assert(!a.brain.vault&&a.brain.order==1&&e.position.y==0);
    }
    events.may=false;
    std::puts("PASS timed throws, action pulses, turn rates, all three May jump tracks");
    std::puts("PASS walk-around, escort, hostage, flag and hold, ranged fire, closing doors");
    encounters(faces);
    if(argc==4){
        std::ifstream ev(argv[1],std::ios::binary),sidecar(argv[2],std::ios::binary);
        assert(events.Load(ev,unsigned(std::stoi(argv[3]))));
        assert(ai.Load(sidecar,events));
    }
}
