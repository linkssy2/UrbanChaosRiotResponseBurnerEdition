#ifdef NDEBUG
#undef NDEBUG
#endif
#include "xbe_roll_call_game.h"
#include "xbe_roll_call.h"
#include <cassert>
#include <cstdio>
#include <sstream>

using namespace roll_call;
using Mesh=std::vector<Triangle>;
namespace fs=std::filesystem;
constexpr float dt=1.f/60;
constexpr Vec away{100000,100000,100000},forward{0,0,1};

static Mesh terrain(bool cover=false){
    Mesh faces={{{-20000,0,-20000},{-20000,0,20000},{20000,0,20000}},
                {{-20000,0,-20000},{20000,0,20000},{20000,0,-20000}}};
    if(cover){
        faces.push_back({{-200,0,50},{200,0,50},{200,300,50}});
        faces.push_back({{-200,0,50},{200,300,50},{-200,300,50}});
    }
    return faces;
}

static void tick(Game& game,const Mesh& faces,Vec feet,Vec aim=forward,PlayerInput input={},bool use=false){
    game.events.Step(dt,feet);
    assert(game.events.initialized);
    bool attack=game.player.Tick(dt,input);
    game.Step(dt,feet,aim,use,attack,faces);
}

// A single initially active opponent or pickup, 100 cm ahead of the player.
static Game fixture(bool pickup=false){
    std::string data="RCEVENT1";
    auto ints=[&](std::initializer_list<int32_t> values){
        data.append(reinterpret_cast<const char*>(values.begin()),4*values.size());
    };
    auto number=[&](float f){data.append(reinterpret_cast<const char*>(&f),4);};
    ints({11,0,1,0,0});number(4);number(4.55f);
    ints({pickup?1:3,pickup?3:0});
    for(int i=0;i<16;++i)number(i==14||(pickup&&i==13)?100.f:i%5==0?1.f:0.f);
    ints({-1,-1,-1,-1,-1,-1,-1,pickup?10:9});data+=pickup?"TestWeapon":"Character";
    ints({0,0,0,0,0,0});
    std::istringstream stream(data);
    Game game;
    assert(game.events.Load(stream,1));
    game.Init();game.Reset(0);
    return game;
}

// Check the action IDs serialized by roll_call_dialogue._cues on the same
// input edges that the live player and AI use. No sound device is required.
static void actionCues(){
    const auto floor=terrain();
    auto game=fixture(true);
    auto count=[&](SoundCue cue){
        const auto& cues=game.events.cues;
        return std::count_if(cues.begin(),cues.end(),[&](const auto& sound){return sound.id==cue;});
    };
    PlayerInput reload{},guard{};
    reload.reload=guard.shield=true;
    --game.player.ammo;
    for(int n=0;n<4;++n)tick(game,floor,{},forward,reload);
    assert(game.player.reloading&&count(PistolLoad)==1);
    for(int n=0;n<4;++n)tick(game,floor,{},forward,guard);
    assert(!game.player.reloading&&count(ShieldUp)==1&&!count(ShieldDown));
    for(int n=0;n<4;++n)tick(game,floor,{});
    assert(count(ShieldDown)==1);

    game=fixture(true);
    game.events.may=true;
    game.player.Reset(true);
    --game.player.ammo;
    for(int n=0;n<=108;++n){
        tick(game,floor,{},forward,reload);
        assert(count(PistolLoad)==(n>=48)&&count(PistolCock)==(n>=84));
        assert(game.player.reloading==(n<108));
    }
    game.events.cues.clear();
    tick(game,floor,{});
    assert(game.player.Equip(Player::Shotgun));
    game.player.ammo=3;
    for(int n=0;n<=96;++n){
        tick(game,floor,{},forward,reload);
        assert(count(ShotgunLoad)==(n>=24)+(n>=36)+(n>=48));
    }
    assert(game.player.ammo==6&&!game.player.reloading&&!count(PistolCock));

    game=fixture();
    game.events.entities[0].role="BurnersBangerBehaviour";
    tick(game,floor,{},forward,guard);
    game.actors[0].attack=0;
    tick(game,floor,{},forward,guard);
    assert(game.actors[0].brain.action==1&&count(EnemyShotgun)==1&&!count(EnemyPistol)&&!count(PlayerHit));
    game.actors[0].attack=0;
    tick(game,floor,{});
    assert(game.player.health<100&&count(EnemyShotgun)==2&&count(PlayerHit)==1);
    game.events.entities[0].role="SaintsAvengerBehaviour";
    game.actors[0].attack=0;
    tick(game,floor,{});
    assert(count(EnemyShotgun)==2&&count(EnemyPistol)==1);

    game=fixture(true);
    game.pickups.clear();
    game.hazards.push_back(0);
    auto& fire=game.events.entities[0];
    fire.kind="FXFire";fire.position={};fire.fireSize={150,150,150};
    fire.matrix[13]=fire.matrix[14]=0;
    tick(game,floor,{670,0,0});
    assert(!count(FireNear));
    tick(game,floor,{500,0,0});
    for(int n=0;n<5;++n)tick(game,floor,{670,0,0});
    assert(count(FireNear)==1&&!count(FireFar));
    tick(game,floor,{800,0,0});
    tick(game,floor,{800,0,0});
    assert(count(FireFar)==1);
    tick(game,floor,{500,0,0});
    game.events.Quench(0);tick(game,floor,{500,0,0});
    assert(count(FireNear)==2&&count(FireFar)==2&&count(FireOut)==1);
    game.Reset(0);
    tick(game,terrain(true),{0,0,150});
    assert(!count(FireNear));
    tick(game,floor,{0,0,150});
    assert(count(FireNear)==1);
    game.Reset(0);
    assert(count(FireFar)==1);
    std::puts("PASS reload, shield, enemy fire, damage and fire loop sound triggers");
}

static void shotContacts(){
    float t=200;
    const Deaths::Segment shape{{0,-12,100},{0,12,100}};
    assert(Game::RayCapsule({},forward,shape,8,t)&&std::abs(t-92)<.001f);
    assert(!Game::RayCapsule({0,0,100},forward,shape,8,t)&&t==92); // escort overlaps eye
    assert(!Game::RayCapsule({8.1f,0,0},forward,shape,8,t));
    assert(Game::RayCapsule({0,40,100},{0,-1,0},shape,8,t)&&std::abs(t-20)<.001f);
    t=30000;
    assert(!Game::RayCapsule({8.25f,0,-28000},forward,shape,8,t));
    assert(Game::RayCapsule({8,0,-28000},forward,shape,8,t)&&t==28100);
    auto g=fixture();
    tick(g,terrain(),{});
    auto& actor=g.actors[0];
    actor.yaw=0;
    g.deaths.binding={0};
    auto& m=g.deaths.meshes.emplace_back();
    m.pose.idle=1;
    m.capsules.push_back({16,8,std::vector<Deaths::Segment>(17,{{40,111,0},{40,150,0}})});
    m.capsules.push_back({9,10,std::vector<Deaths::Segment>(17,{{0,165,0},{0,175,0}})});
    const auto floor=terrain();
    Game::HitRegion part=Game::HitChest;
    assert(g.AimTarget({0,137,0},forward,floor)==-1); // empty space between shapes
    assert(g.AimTarget({-40,137,0},forward,terrain(true))==-1);
    assert(g.AimTarget({-40,137,0},forward,floor,&t,nullptr,&part)==0&&part==Game::HitLeftArm);
    assert(g.Shot({-40,137,0},forward,floor)==HitFlesh&&actor.hp==87.5f);
    // Move the arm and turn the whole model. The reticle and gun follow the
    // same half-frame, including the last-to-first transition of a loop.
    actor.motion=1;actor.stride=3.5f;
    m.capsules[0].keys[4]={{80,111,0},{80,150,0}};
    assert(g.AimTarget({-40,137,0},forward,floor)==-1);
    actor.yaw=1.57079633f;
    assert(g.AimTarget({-100,137,160},{1,0,0},floor,&t,nullptr,&part)==0&&part==Game::HitLeftArm);
    assert(g.Shot({-100,137,160},{1,0,0},floor)==HitFlesh&&actor.hp==75);
    std::vector<Game::Contact> hits;
    g.Shot({-100,137,160},{1,0,0},floor,nullptr,&hits);
    g.Shot({0,170,0},forward,floor,nullptr,&hits);
    assert(hits.size()==1&&hits.front().part==Game::HitHead&&hits.front().damage==50&&actor.hp==75);
    g.ApplyShot(hits.front());assert(!actor.alive);
    assert(Game::SpawnHealth("BurnersBangerBehaviour",true)==50);
    assert(Game::SpawnHealth("BurnersBangerBehaviour",false)==75);
    assert(Game::SpawnHealth("SaintsProphetBehaviour",false)==150);
    assert(Game::SpawnHealth("MedicForPlayersTeam",false)==125);
    auto may=fixture();
    tick(may,floor,{});
    may.events.may=true;
    may.player.weapon=Player::Shotgun;
    auto& body=may.actors[0];
    for(int n=0;n<7;++n){
        may.ApplyShot({0,Game::HitHead,forward,2});
        may.ApplyShot({0,Game::HitLeftLeg,forward,2});
    }
    assert(body.hp==79&&body.headPellets==7&&body.legPellets==7);
    may.ApplyShot({0,Game::HitRightLeg,forward,2});
    assert(body.hp==25&&!body.legPellets);
    may.ApplyShot({0,Game::HitHead,forward,2});
    assert(!body.alive);
    std::puts("PASS capsule entries, skin motion, occlusion, region damage, shotgun priority and counters");
}

static void synthetic(){
    shotContacts();
    actionCues();
    auto floor=terrain(),wall=terrain(true);
    PlayerInput fire{},guard{};
    fire.fire=guard.shield=true;
    auto game=fixture();
    for(int key:{Events::Pistol,Events::Blood,Events::Gas,Events::Dust,Events::Concrete,
                 Events::Sparks,Events::SmallFlame,Events::GreyDust,Events::Wood}){
        Events::Emitter fx{key,0,{}};
        fx.data[3]=.5f;
        if(key==Events::Gas)fx.data[25]=30;
        game.events.emitters.push_back(fx);
    }
    tick(game,wall,{},forward,fire);
    assert(!game.impactHit&&std::fabs(game.impact.z-50)<.001f);
    assert(game.bursts.size()==1&&game.bursts.front().preset==Events::Dust);
    assert(game.bursts[0].normal.z<-.99f&&game.bursts[0].center.z<50);
    assert(game.AimTarget({0,137,0},forward,wall)==-1);
    assert(game.AimTarget({0,137,0},forward,floor)==0);
    game.events.surfaces={0,0,1,1};
    Game::Surface surface;
    assert(game.Shot({0,137,0},forward,wall,&surface)==HitWall&&surface.material==1);
    auto check=[&](unsigned material,std::initializer_list<int> layers){
        game.bursts.clear();
        game.SurfaceImpact(game.impact,{material,surface.normal});
        assert(game.bursts.size()==layers.size());
        size_t n=0;
        for(auto layer:layers)assert(game.bursts[n++].preset==layer);
    };
    check(1,{Events::GreyDust,Events::Concrete,Events::SmallFlame});
    check(2,{Events::Sparks,Events::SmallFlame});
    check(22,{Events::Sparks,Events::SmallFlame});
    check(3,{Events::Wood});
    check(4,{Events::GreyDust,Events::Sparks,Events::SmallFlame});
    check(8,{});
    check(5,{Events::Dust,Events::Concrete,Events::SmallFlame});
    for(int i=0;i<70;++i)tick(game,wall,{});
    assert(game.bursts.empty());
    assert(game.actors[0].hp==100&&game.player.health==100);
    tick(game,floor,{},forward,fire);
    assert(game.impactHit&&game.actors[0].hp<100);
    assert(game.bursts.size()==1&&game.bursts.front().preset==Events::Blood);
    game.BurstAt({},Events::Gas);
    assert(game.bursts.size()==2&&game.bursts.back().lifetime==30.5f);
    game.Reset(0);
    assert(game.bursts.empty());
    for(int i=0;i<60;++i)tick(game,floor,{},forward,guard);
    assert(game.player.health==100);
    for(int i=0;i<70;++i)tick(game,floor,{},{0,0,-1},guard);
    assert(game.player.health<100);
    game.Reset(0);
    assert(game.player.Equip(Player::Taser));
    tick(game,floor,{},forward,fire);
    for(int i=0;i<60;++i)tick(game,floor,{});
    assert(game.actors[0].hp==100&&game.actors[0].stun>0&&game.player.health==100);
    game.Reset(0);
    assert(game.player.Equip(Player::PipeBomb));
    auto down=Direction({0,-1,.4f});
    tick(game,floor,{},down,fire);
    assert(game.player.primed&&game.throws.empty());
    tick(game,floor,{},down);
    assert(game.throws.size()==1&&game.throws[0].velocity.y<0);
    for(int i=0;i<12;++i)tick(game,floor,{});
    assert(game.throws.size()==1&&game.throws[0].velocity.y>0&&game.actors[0].hp==100);
    for(int i=0;i<150;++i)tick(game,floor,{});
    assert(game.throws.size()==1&&game.throws[0].resting&&game.actors[0].hp==100);
    for(int i=0;i<18;++i)tick(game,floor,{});
    assert(game.throws.empty()&&game.actors[0].hp<100);
    for(bool may:{false,true}){
        Game::Throw bottle{{0,170,40},{0,0,1200},20,32,Player::Molotov,true};
        assert(!bottle.Advance(dt,may,wall));
        assert(std::abs(bottle.velocity.z+480)<.1f&&bottle.pos.z<50);
        assert(std::abs(bottle.velocity.y+(may?1000.f:980.f)*dt*.4f)<.001f);
        for(int i=0;i<60&&bottle.life>0;++i)bottle.Advance(dt,may,floor);
        assert(!bottle.life&&std::abs(bottle.pos.y)<.01f);
    }
    game.Reset(0);
    game.throws.push_back({{0,50,-350},{},dt,0,Player::CS});
    tick(game,wall,{});
    assert(game.throws.empty()&&game.clouds.size()==1&&!game.actors[0].stun);
    for(int i=0;i<62;++i)tick(game,floor,{});
    assert(game.actors[0].stun>0);
    game.Reset(0);
    assert(game.clouds.empty());
    assert(game.player.Equip(Player::Molotov));
    tick(game,floor,{},down,fire);
    for(int i=0;i<20;++i)tick(game,floor,{});
    assert(game.throws.empty()&&game.fires.size()==1&&game.fires[0].life>9);
    game.Reset(0);
    assert(game.player.Equip(Player::Bat));
    tick(game,floor,{0,0,-150},forward,fire);
    assert(!game.impactHit&&game.actors[0].hp==100);
    auto rack=fixture(true);
    tick(rack,wall,{},forward,{},true);
    assert(rack.use<0&&rack.player.weapon==Player::Pistol);
    tick(rack,floor,{0,0,-55},forward,{},true);
    assert(rack.use<0&&rack.player.weapon==Player::Pistol);
    tick(rack,floor,{},forward,{},true);
    assert(rack.use==0&&rack.player.weapon==Player::Rifle);
    auto health=fixture(true);
    health.events.entities[0].kind="DM_HealthPoint";
    health.events.entities[0].position.y=0;
    health.player.health=25;
    auto aim=Direction(health.Target(0)-Vec{0,170,0});
    tick(health,wall,{},aim,{},true);
    assert(health.player.health==25);
    tick(health,floor,{},aim,{},true);
    assert(health.player.health==100&&health.use<0&&!health.events.Active(0));
    auto button=fixture(true);
    button.events.entities[0].kind="ButtonProp";
    button.events.entities[0].bits|=8;
    button.buttons.push_back(0);
    button.pickups.clear();
    button.events.entities[0].position.y=170;
    tick(button,floor,{},Direction(button.Target(0)-Vec{0,170,0}),fire);
    assert(button.impactHit&&button.events.Operated(0));
    for(int hz:{30,60,120,144}){
        button.Reset(0);
        auto& prop=button.events.entities[0];
        prop.bits=5;prop.item=50;
        const Vec face=Direction(button.Target(0)-Vec{0,170,0});
        auto press=[&](bool start,Vec dir){button.Step(1.f/hz,{},dir,start,false,floor);};
        press(true,face);
        assert(button.operating==0&&button.OperationProgress()>0);
        press(false,face*(-1));
        assert(button.operating==-1&&!button.events.Operated(0));
        for(int i=0;i<hz/2-1;++i)press(i%2==0,face);
        assert(!button.events.Operated(0)&&button.OperationProgress()>.9f);
        press(false,face);
        assert(button.events.Operated(0)&&button.OperationProgress()==0);
    }
    std::puts("PASS timed button use, cancellation and repeated presses at 30/60/120/144 Hz");
    std::puts("PASS cover, shield direction, taser stun, grenade impact, melee and pickup reach");
}

static void defeat(Game& game,unsigned id,const Mesh& floor){
    assert(game.events.Active(id)&&game.actors.at(id).alive);
    for(int n=0;n<360&&game.events.Active(id);++n){
        auto p=game.events.entities[id].position;
        PlayerInput input{};
        input.fire=n%6==0;
        tick(game,floor,p-Vec{0,0,90},forward,input);
    }
    assert(!game.events.Active(id)&&!game.actors[id].alive);
}

static void testRoom(Game& game,const Mesh& faces){
    assert(game.pickups.size()==9);
    // Use the open aisle in 0-99. The old map-float interpretation moved
    // just 80 cm here instead of the controller's 500 cm in one second.
    for(int hz:{30,60,120,144}){
        Walker w;
        const Vec start{-430,0,250};
        auto travel=[&](float f,float s){
            w.Reset(start,faces);
            for(int n=0;n<hz;++n)game.Move(w,1.f/hz,f,s,0,-1,faces);
            return Length(w.feet-start);
        };
        assert(std::abs(travel(1,0)-500)<.1f);
        assert(std::abs(travel(0,1)-500)<.1f);
        assert(std::abs(travel(1,1)-500)<.1f);
        game.player.crouched=true;
        assert(std::abs(travel(1,0)-250)<.1f&&std::abs(travel(0,1)-150)<.1f);
        game.player.crouched=false;game.player.shield=true;
        assert(std::abs(travel(1,0)-150)<.1f);
        game.player.shield=false;
    }
    std::puts("PASS 0-99 ground travel 500 cm/s, diagonal, crouch and shield at 30/60/120/144 Hz");
    unsigned found=0;
    for(unsigned id:game.pickups){
        const auto& e=game.events.entities[id];
        // Use the two aisles in front of the display tables. The item's own
        // collision must not obstruct the hand-off, but a wall still must.
        Vec feet{std::fmin(e.position.x,-260.f),0,e.position.z>350?300.f:e.position.z};
        assert(std::fabs(Trace(feet+Vec{0,170,0},{0,-1,0},200,faces)-170)<.01f);
        auto dir=Direction(e.position-(feet+Vec{0,170,0}));
        tick(game,faces,feet,dir*(-1),{},true);
        assert(game.use!=int(id));
        tick(game,faces,feet,dir);
        assert(game.use==int(id));
        tick(game,faces,feet,dir,{},true);
        assert(game.player.weapon==e.item&&game.status==WeaponName(e.item));
        found|=1u<<e.item;
    }
    assert(found==0x3db8);
    PlayerInput swap{};swap.swap=true;
    tick(game,faces,away,forward,swap);
    assert(game.player.weapon==Player::Pistol);
    tick(game,faces,away);
    tick(game,faces,away,forward,swap);
    assert(game.player.weapon==game.events.entities[game.pickups.back()].item);
}

static void rangeAnimation(const Map& room){
    const auto& people=room.people;
    auto casualty=std::find_if(people.ranges.begin(),people.ranges.end(),[](auto& r){return r.actor==3;});
    assert(casualty!=people.ranges.end());
    const auto& injured=people.poses.at(casualty-people.ranges.begin());
    assert(injured.special==ActorPose::Injured&&room.game.Sample(3,injured).lane==3);
    // The Blazer's SKTP idle loop is 3.8 s and his throw is 49/30 s.
    // Exercise the same action clock as Draw, independent of movement speed.
    const auto it=std::find_if(people.ranges.begin(),people.ranges.end(),[](auto& r){return r.actor==15;});
    assert(it!=people.ranges.end());
    const auto& pose=people.poses.at(it-people.ranges.begin());
    assert(std::abs(1/pose.idle-3.8f)<.001f&&std::abs(1/pose.attack-49.f/30)<.001f);
    for(int hz:{30,60,120,144}){
        Game g;
        g.actors.resize(16);
        auto& actor=g.actors[15];
        actor.action=4;actor.sinceAction=0;
        const float frameTime=1.f/hz;
        for(int i=0;i<2*hz;++i){
            auto poseNow=g.Sample(15,pose);
            float progress=i*frameTime*30.f/49;
            if(progress<.9999f){
                assert(poseNow.lane==2&&std::abs(poseNow.frame-3*progress)<.001f);
            }else if(progress>1.0001f)assert(poseNow.lane==1);
            actor.sinceAction+=frameTime;
            g.flameClock+=frameTime;
        }
    }
    std::puts("PASS 0-99 Blazer 3.8 s idle and 49/30 s throw at 30/60/120/144 Hz");
}

static void rangeRubble(Map& map){
    auto& g=map.game;
    auto& rubble=g.actors.at(9);
    for(unsigned i=0;i<60;++i)g.events.Step(dt,away);
    g.SyncDoors(map.faces,map.walker);
    assert(g.events.ready&&g.doors.size()==1&&g.doors.front().id==9&&g.doors.front().closed);
    auto& panel=g.doors.front();
    const auto from=(panel.lower.a+panel.lower.c)*.5f-forward*50;
    assert(std::abs(Trace(from,forward,100,map.faces)-50)<.1f);
    assert(g.player.Equip(Player::MachinePistol));
    g.Shot(from,forward,map.faces);
    assert(g.impactHit&&rubble.hp>0&&rubble.hp<25&&rubble.motion==1);
    for(unsigned i=0;i<26;++i)g.Step(dt,map.walker.feet,forward,false,false,map.faces);
    assert(rubble.motion==0&&panel.closed);
    assert(g.player.Equip(Player::Pistol));
    g.Shot(from,forward,map.faces);
    g.SyncDoors(map.faces,map.walker);
    assert(g.events.Defeated(9)&&!panel.closed&&Trace(from,forward,100,map.faces)>50.1f);
    for(unsigned i=0;i<90;++i)g.Step(dt,map.walker.feet,forward,false,false,map.faces);
    assert(rubble.motion==4&&rubble.stride==3);
    map.Spawn(0);
    assert(panel.closed&&rubble.hp==25&&rubble.motion==0&&rubble.stride==0);
    std::puts("PASS 0-99 rubble hit, jiggle, destruction, collision release and reset");
}

static void gate(const Entry& entry,const fs::path& maps){
    const unsigned id=entry.may?258:316, block=entry.may?664:172;
    Map map;
    auto path=(maps/(entry.may?"may":"october")/(std::string(entry.label)+".rcmap")).string();
    assert(map.Load(path.c_str()));
    Entry local=entry;local.path=path.c_str();
    assert(map.LoadGame(local));
    auto& g=map.game;
    for(int i=0;i<800;++i)g.events.Step(dt,away);
    g.SyncDoors(map.faces,map.walker);
    assert(g.events.ready&&g.events.Active(id)&&g.events.Active(block));
    auto it=std::find_if(g.doors.begin(),g.doors.end(),[&](auto& d){return d.id==id;});
    assert(it!=g.doors.end()&&it->closed);
    const Vec center=(it->lower.a+it->lower.c)*.5f;
    Vec dir=entry.may?forward:Vec{1,0,0};
    auto from=center-dir*60;
    assert(std::abs(Trace(from,dir,120,map.faces)-60)<.1f);
    g.Shot(from,dir,map.faces);
    assert(g.impactHit&&!g.events.Active(id)&&!g.events.Active(block));
    g.SyncDoors(map.faces,map.walker);
    assert(!it->closed&&Trace(from,dir,120,map.faces)>60.1f);
    map.Spawn(0);
    assert(it->closed&&g.actors[id].hp==25);
    std::puts("PASS original gate, collision, damage, destruction script and restart");
}

// Exercise the same sight, use, scripted barrier and trigger path as the UI.
// Place the player near each encounter to isolate it from unrelated fights.
static void rescue(const Entry& entry,const fs::path& maps){
    Map map;
    auto path=(maps/(entry.may?"may":"october")/(std::string(entry.label)+".rcmap")).string();
    Entry local=entry;local.path=path.c_str();
    assert(map.Load(path.c_str())&&map.LoadGame(local));
    auto& game=map.game;
    auto& e=game.events;
    if(map.cine.active)assert(!map.cine.Step(0,e,true));
    for(int n=0;n<800;++n)e.Step(dt,away);
    assert(e.ready);
    auto step=[&](Vec p,Vec aim=forward,bool use=false){
        e.Step(dt,p);
        game.SyncDoors(map.faces,map.walker);
        game.Step(dt,p,aim,use,false,map.faces);
        assert(e.initialized);
    };
    auto pickup=[&](unsigned id){
        assert(e.Rescue(id)==1&&game.actors[id].alive);
        auto origin=e.entities[id].position;
        for(int i=0;i<12&&game.carried<0;++i){
            Vec p=origin+Vec{std::sin(i*.523599f)*95,0,std::cos(i*.523599f)*95};
            map.walker.Reset(p,map.faces);
            p=map.walker.feet;
            if(std::abs(p.y-origin.y)>36)continue;
            step(p,Direction(game.Target(id)-p-Vec{0,170,0}),true);
        }
        assert(game.carried==int(id));
    };
    auto deliver=[&](Vec location,unsigned flag){
        map.walker.Reset(location,map.faces);
        auto feet=map.walker.feet;
        assert(std::abs(feet.y-location.y)<4);
        step(feet);step(feet);
        assert(e.Flag(flag));
        step(feet,forward,true);
        assert(game.carried==-1);
    };
    if(entry.may){
        step({4310,1262,9280});
        pickup(e.Active(391)?391:203);
        deliver({5058,800,8057},11);
    }else{
        step(map.walker.feet);
        const auto origin=e.entities.at(27).position;
        for(int n=0;n<120;++n)step(map.walker.feet);
        assert(Length(e.entities[27].position-origin)<1&&!e.Operated(27));
        map.walker.Reset(origin-Vec{0,0,95},map.faces);
        const Vec feet=map.walker.feet;
        step(feet,Direction(game.Target(27)-feet-Vec{0,170,0}),true);
        assert(game.actors[27].escort);
        for(int n=0;n<75;++n)step(feet);
        assert(std::abs(e.entities[27].position.x-feet.x)>75);
        std::puts("PASS firefighter waits for Escort then clears the player's aim");
        step(away);
        auto it=std::find_if(game.doors.begin(),game.doors.end(),[](auto& d){return d.id==180;});
        assert(it!=game.doors.end()&&it->closed&&!e.Rescue(183));
        const Vec center=(it->lower.a+it->lower.c)*.5f;
        for(int n=0;n<6;++n)game.Shot(center+Vec{60,0,0},{-1,0,0},map.faces);
        assert(!e.Active(180)&&!e.Flag(33)); // Debris event waits 100 ms.
        for(int n=0;n<14;++n)step(away);
        assert(e.Flag(33));
        pickup(183);
        deliver({-671,-101,95},81);
        assert(e.Flag(35));
    }
    map.Spawn(0);
    assert(game.carried==-1&&e.outcome==Events::Outcome::Running);
    std::puts("PASS rescue pickup, real landing, scripted handoff, set down and restart");
}

// Feed only the player trigger positions and combat outcomes. The chief
// and fireman must cross the real mesh and reach the rendezvous themselves.
static void fireCrew(Entry entry,const fs::path& maps){
    Map map;
    auto path=(maps/"may"/"2-01.rcmap").string();
    entry.path=path.c_str();
    assert(map.Load(entry.path)&&map.LoadGame(entry));
    auto& g=map.game;
    auto& e=g.events;
    for(int n=0;n<780;++n)e.Step(dt,away);
    assert(e.ready&&e.Active(281));
    bool greetingChecked=false;
    auto step=[&](Vec p){
        e.Step(dt,p);
        for(unsigned i:g.people)if(e.entities[i].hostile&&e.Active(i))e.Remove(i);
        g.SyncDoors(map.faces,map.walker);
        g.Step(dt,p,forward,false,false,map.faces);
        if(!greetingChecked&&g.actors[281].brain.greeting==281){
            // The optional approach line may only follow the two-part
            // greeting when close to the chief and looking at him.
            auto chief=g.actors[281];
            auto script=e;
            script.cues.clear();
            auto face=[&](Vec look){
                auto feet=script.entities[281].position-forward*150;
                g.ai.Step(281,chief,script,g.player,dt,feet,feet+Vec{0,170,0},look,map.faces);
            };
            for(int i=0;i<300;++i)face(forward);
            for(int i=0;i<15;++i)face(forward*(-1));
            assert(script.cues.empty());
            face(forward);face(forward);
            assert(script.cues.size()==1&&script.cues[0].id==0x40000000u+281);
            greetingChecked=true;
        }
    };
    step({960,0,-360});step({1640,0,2825});
    for(int n=0;n<5400&&g.actors[348].brain.order<5;++n)step({2810,0,4500});
    assert(greetingChecked&&e.Flag(48)&&e.Flag(12)&&e.Flag(13));
    assert(e.Flag(41)&&g.actors[281].brain.order==13&&g.actors[348].brain.order==5);
    assert(std::any_of(e.cues.begin(),e.cues.end(),[](auto cue){return cue.id==0x40000000u+283;}));
    assert(Length(e.entities[348].position-Vec{4962,0,5649})<43);
    assert(g.actors[348].spraying&&e.Active(447));
    auto fire=e.entities[447].position;
    float old=g.player.health;
    for(int n=0;n<40;++n)g.FireStep(dt,fire,map.faces);
    assert(g.player.health==old-4&&g.actors[447].water>.6f);
    auto wall=map.faces;
    wall.push_back({{4700,0,5770},{5300,0,5770},{5300,400,5770}});
    wall.push_back({{4700,0,5770},{5300,400,5770},{4700,400,5770}});
    float water=g.actors[447].water;
    g.FireStep(dt,away,wall);
    assert(!g.actors[348].spraying&&g.actors[447].water==water);
    for(int n=0;n<320;++n)step({2810,0,4500});
    assert(!e.Active(447)&&!e.Flag(15));
    g.Reset(0);
    assert(!g.heat&&!g.actors[447].water&&!g.actors[348].spraying);
    std::puts("PASS May crew, fire damage, blocked stream, suppression and reset");
}

static void liftRide(Entry entry,const fs::path& maps){
    Map map;
    auto path=(maps/"october"/"4-01.rcmap").string();
    entry.path=path.c_str();
    assert(map.Load(entry.path)&&map.LoadGame(entry));
    auto& g=map.game;
    auto& e=g.events;
    auto& lift=g.lift;
    assert(lift.face&&!lift.Riding());
    if(map.cine.active)assert(!map.cine.Step(0,e,true));
    for(int n=0;n<60;++n)e.Step(dt,away);
    e.Step(dt,{-16242,577,13181});e.Step(dt,{-15562,602,13159});
    assert(e.Rescue(353)==2&&e.RescueStart(353));
    auto& a=g.actors[353];
    a.alive=a.escort=true;
    a.walker.Reset({-14278,-450,10001},map.faces);
    e.entities[353].position=a.walker.feet;
    map.walker.Reset({-14165,-450,10001},map.faces);
    auto walk=[&](float speed,bool follow){
        auto& p=map.walker.feet;
        e.Step(dt,p);
        if(!lift.Riding()){
            map.walker.Step(dt,speed,0,false,map.faces);
            if(follow)g.ai.Follow(353,a,e,dt,p,map.faces);
        }
        map.LiftStep(dt);
        assert(e.outcome==Events::Outcome::Running);
    };
    // Walk to the boarding spot, stopping before the far wall of the cab.
    for(int n=0;n<310&&map.walker.feet.x<-13755;++n)walk(e.forwardSpeed,false);
    assert(lift.called&&e.Flag(46)&&!e.Flag(15)&&!lift.Riding());
    for(int n=0;n<450&&!lift.Riding();++n)walk(0,true);
    assert(lift.Riding()&&e.Flag(15));
    for(int n=0;n<254;++n)walk(0,true);
    assert(g.actors[382].stride==1&&std::abs(map.walker.feet.y)<60);
    for(int n=0;n<280;++n)walk(0,true);
    assert(!lift.Riding()&&g.actors[382].stride==0&&std::abs(map.walker.feet.y-495.385f)<.1f);
    for(int n=0;n<330&&map.walker.feet.x>-14195;++n)walk(-e.forwardSpeed,true);
    assert(e.Flag(47)&&a.walker.feet.y>499&&a.walker.feet.x<-14000&&map.walker.feet.y>499);
    map.Spawn(0);
    assert(!lift.called&&!lift.time&&!e.Flag(15)&&map.faces[lift.face].a.y<-480);
    auto& d=g.deaths;
    d.Spawn(47,{},0,{}); // A single hostage-taker pistol retires.
    assert(d.drops.empty());
    d.Spawn(241,{},0,{}); // The Avenger uses one gun per hand.
    assert(d.drops.size()==2&&Length(d.drops[0].initial.pivot-d.drops[1].initial.pivot)>10);
    d.Spawn(41,{},0,{});
    assert(d.drops.size()==3);
    auto& saw=d.drops.back();
    assert(d.meshes[saw.mesh].weapons[saw.part].kind==Deaths::Weapon::Saw);
    g.Reset(0);
    assert(d.drops.empty());
    std::puts("PASS October pistol exception, dual sockets, saw and reset");
    std::puts("PASS manager boards, operates lift, rides with player, exits at upper landing and restarts");
}

static void droppedItems(Game& g,unsigned id,const Mesh& floor){
    auto& d=g.deaths;
    const Vec eye{0,160,-500};
    const auto& mesh=d.meshes[d.binding.at(id)];
    assert(mesh.weapons.size()==1&&mesh.weapons[0].kind==Deaths::Weapon::Gun);
    const auto& w=mesh.weapons[0];
    for(float rate:{30.f,60.f,120.f,144.f}){
        d.Reset();
        const ActorSample pose{1,3.5f,1};
        d.Spawn(id,{},0,forward*180,false,pose);
        assert(d.drops.size()==1);
        auto& gun=d.drops[0];
        auto grip=d.bodies[0].facing.Map((w.keys[8].pivot+w.keys[5].pivot)*.5f);
        assert(Length(gun.current.pivot-grip)<.001f);
        g.events.cues.clear();
        for(int n=0;n<int(rate*.2f);++n)d.Step(1/rate,eye,forward,floor,&g.events);
        auto pos=gun.current.pivot;
        assert(!gun.landed&&std::abs(grip.y-pos.y-700*gun.age*gun.age)<.001f);
        assert(Length(gun.initial.axes.y-gun.current.axes.y)+Length(gun.initial.axes.z-gun.current.axes.z)>.05f);
        for(int n=0;n<int(rate);++n)d.Step(1/rate,eye,forward,floor,&g.events);
        assert(gun.landed&&std::abs(gun.current.pivot.y-9)<.001f);
        assert(gun.current.pivot.x==grip.x&&gun.current.pivot.z==grip.z);
        assert(!gun.current.axes.y.y&&!gun.current.axes.z.y&&std::abs(gun.current.axes.x.y)==1);
        assert(g.events.cues.size()==1&&g.events.cues[0].id==GunFloorRattle&&g.events.cues[0].positional);
    }
    for(int n=0;n<260;++n)d.Step(dt,away,forward,floor);
    d.Step(dt,eye,forward,floor);
    for(int n=0;n<260;++n)d.Step(dt,away,forward,floor);
    assert(d.drops.size()==1);
    for(int n=0;n<60;++n)d.Step(dt,away,forward,floor);
    assert(d.drops.empty());
    d.Reset();
    d.Spawn(id,{},0,{},false);
    for(int n=0;n<100;++n)d.Step(dt,eye,forward,{});
    assert(d.drops.empty());
    d.Reset();
    d.Spawn(g.events.may?11:169,{},0,{},false);
    g.events.cues.clear();
    for(int i=0;i<70;++i)d.Step(dt,eye,forward,floor,&g.events);
    assert(d.drops.size()==1&&d.drops[0].landed&&g.events.cues.size()==1&&g.events.cues[0].id==BatDrop);
    for(int i=0;i<320;++i)d.Step(dt,eye,forward*(-1),floor);
    assert(d.bodies.empty()&&d.drops.empty()==g.events.may);
    d.Reset();
    if(!g.events.may){
        d.Spawn(120,{},0,{},false,{2,1,1});
        assert(d.drops.empty()); // already thrown
        d.Spawn(120,{},0,{},false);
        assert(d.drops.size()==1);
        g.events.cues.clear();
        for(int i=0;i<60;++i)d.Step(dt,eye,forward,floor,&g.events);
        assert(d.drops.empty()&&g.events.cues.empty());
        d.Reset();
    }
    std::puts("PASS grip interpolation, gun and bat trajectories, landing cues, cleanup, missing support and throw guard");
}

static void casualties(Entry entry,const fs::path& maps){
    Map map;
    auto path=(maps/(entry.may?"may":"october")/"2-01.rcmap").string();
    entry.path=path.c_str();
    assert(map.Load(entry.path)&&map.LoadGame(entry));
    auto& g=map.game;
    auto& d=g.deaths;
    auto floor=terrain();
    const unsigned id=entry.may?169:73;
    for(int i=0;i<(entry.may?770:60);++i)
        tick(g,floor,entry.may?Vec{3323.75f,-65,14967.09f}:away);
    assert(g.actors.at(id).alive&&d.bodies.empty());
    assert(Game::HitPart({-21,134,0},0)==Game::HitLeftArm);
    assert(Game::HitPart({21,134,0},0)==Game::HitRightArm);
    assert(Game::HitPart({0,40,17},1.570796f)==Game::HitLeftLeg);
    assert(Game::HitPart({0,51,-17},1.570796f)==Game::HitRightLeg);
    assert(Game::HitPart({2,138,25},0)==Game::HitChest);
    assert(Game::HitPart({2,171,13},0)==Game::QuickHit);
    auto& actor=g.actors[id];
    const auto& mesh=d.meshes.at(d.binding.at(id));
    assert(mesh.capsules.size()==10);
    for(const auto& c:mesh.capsules)assert(c.keys.size()==(entry.may?37u:49u));
    if(!d.hitRates.empty()){
        assert(d.hitRates.size()==(entry.may?5u:8u));
        assert(mesh.weapons.front().keys.size()==17+4*d.hitRates.size());
        const auto hp=actor.hp;
        g.Hit(id,1,false,{},Game::HitLeftArm);
        g.Hit(id,1,false,{},Game::HitRightLeg); // same burst
        assert(actor.hp==hp-2&&actor.hitLane==5);
        actor.hitTime=.125f/d.hitRates.at(1);
        const auto pose=g.Sample(id,mesh.pose);
        assert(pose.lane==5&&std::abs(pose.frame-1)<.001f&&pose.weight==1);
    }
    g.Hit(id,200,true);
    assert(g.actors[id].stun&&g.actors[id].alive&&d.bodies.empty()&&d.drops.empty());
    if(!d.hitRates.empty()){
        assert(entry.may?actor.hitLane==4:actor.hitLane>=9&&actor.hitLane<12);
        actor.hitTime=(entry.may?.125f:.05f)/d.hitRates.at(actor.hitLane-4);
        const auto pose=g.Sample(id,mesh.pose);
        assert(pose.lane==actor.hitLane&&std::abs(pose.frame-1)<.001f);
    }else assert(actor.hitLane==0);
    g.Hit(id,200,false,forward*170);
    assert(!g.events.Active(id)&&!g.actors[id].alive&&d.bodies.size()==1&&d.bodies[0].physics);
    assert(!entry.may||g.events.Flag(31));
    assert(d.drops.size()==1);
    if(!d.hitRates.empty()){
        auto grip=mesh.weapons.front().keys.at(2+4*actor.hitLane).pivot;
        auto expected=d.bodies.front().origin+d.bodies.front().facing.Map(grip);
        assert(Length(d.drops.front().initial.pivot-expected)<.01f);
    }
    droppedItems(g,id,floor);
    const Vec eye{0,160,-500};
    for(unsigned i=0;i<6;++i)d.Spawn(id,{float(i*75),0,0},0,forward*170);
    assert(d.bodies[4].physics&&!d.bodies[5].physics);
    for(int i=0;i<390;++i)d.Step(dt,eye,forward,floor);
    assert(d.bodies.size()==6);
    for(auto& b:d.bodies){
        assert(b.placed&&b.spread>0&&std::abs(b.pool.y)<.01f);
        if(!b.physics)continue;
        assert(b.sleeping&&b.grounded);
        for(unsigned i=0;i<d.Count()+d.tips;++i)assert(Length(b.p[i]-b.origin)<320);
    }
    for(int i=0;i<310;++i)d.Step(dt,eye,forward*(-1),floor);
    assert(d.bodies.empty());
    d.Spawn(id,{0,500,0},0,{},false);
    for(int i=0;i<300;++i)d.Step(dt,eye,forward,floor);
    assert(d.bodies.size()==1&&d.bodies.front().placed&&!d.bodies.front().spread);
    g.Reset(0);
    assert(d.bodies.empty());
    std::printf("PASS %s stun, kill, five physics slots, death clip, supported pools, cleanup and reset\n",
                entry.may?"May":"October");
}

// Optional private conversion outputs. Never require a disc for public tests.
static void actual(const fs::path& dir,const fs::path& maps){
    auto floor=terrain();
    for(auto entry:Catalog){
        std::string key=entry.may?"may":std::string("oct-")+entry.label;
        std::ifstream stream(maps.empty()?dir/(key+".rcevt"):
            maps/(entry.may?"may":"october")/(std::string(entry.label)+".rcevt"),std::ios::binary);
        if(!maps.empty()&&(entry.may||key=="oct-1-01"))gate(entry,maps);
        if(!maps.empty()&&(entry.may||key=="oct-2-01")){
            rescue(entry,maps);
            casualties(entry,maps);
        }
        if(!maps.empty()&&key=="oct-4-01")liftRide(entry,maps);
        if(!maps.empty()&&entry.may)fireCrew(entry,maps);
        Game game;
        unsigned starts=entry.may||key=="oct-4-01"?2:3;
        assert(game.events.Load(stream,starts));
        game.Init();game.Reset(0);
        auto wait=[&](int frames,Vec p=away){
            for(int i=0;i<frames;++i)tick(game,floor,p);
        };
        if(entry.may){
            wait(590,{3323.75f,-65,14967.09f});
            assert(!game.actors.at(169).alive);
            wait(180,{3323.75f,-65,14967.09f});
            defeat(game,169,floor);
            assert(game.events.Flag(31));
        }else if(key=="oct-2-01"){
            wait(60);
            assert(!game.actors.at(120).alive);
            defeat(game,73,floor);assert(!game.events.Flag(12));
            defeat(game,81,floor);assert(game.events.Flag(12));
            wait(130);defeat(game,120,floor);assert(game.events.Flag(17));
        }else if(key=="oct-0-99"){
            Map room;
            if(!maps.empty()){
                auto path=(maps/"october"/"0-99.rcmap").string();
                entry.path=path.c_str();
                assert(room.Load(entry.path)&&room.LoadGame(entry));
                rangeAnimation(room);
                rangeRubble(room);
            }
            testRoom(game,maps.empty()?floor:room.faces);
        }else wait(900);
        assert(game.events.ready);
        std::printf("PASS %s %zu actors %zu pickups\n",key.c_str(),game.people.size(),game.pickups.size());
    }
}

int main(int argc,char** argv){
    std::setvbuf(stdout,nullptr,_IONBF,0);
    synthetic();
    if(argc>1)actual(argv[1],argc>2?argv[2]:"");
}
