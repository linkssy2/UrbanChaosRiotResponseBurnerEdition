#pragma once
#include "xbe_roll_call_events.h"
#include "xbe_roll_call_player.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>
#include <queue>

namespace roll_call {
inline Vec operator+(Vec a,Vec b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec operator-(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec operator*(Vec a,float b){return {a.x*b,a.y*b,a.z*b};}
inline float Dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec Cross(Vec a,Vec b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float Length(Vec a){return std::sqrt(Dot(a,a));}
inline Vec Direction(Vec a){return a*(1.f/std::max(.0001f,Length(a)));}

// Two-sided ray queries against the same authored collision used by the walker.
inline float Trace(Vec from,Vec aim,float limit,const std::vector<Triangle>& faces,size_t* face=nullptr){
    if(face)*face=faces.size();
    for(const auto& t:faces){
        const auto e=t.b-t.a,f=t.c-t.a,p=Cross(aim,f);
        const float det=Dot(e,p);
        if(std::abs(det)<.0001f)continue;
        auto delta=from-t.a;
        const float u=Dot(delta,p)/det;
        // At the diagonal shared by two faces, single-precision rounding
        // can put a centre shot just outside both triangles.
        constexpr float edge=1e-6f;
        if(u<-edge||u>1+edge)continue;
        const auto q=Cross(delta,e);
        const float v=Dot(aim,q)/det;
        if(v<-edge||u+v>1+edge)continue;
        float z=Dot(f,q)/det;
        if(z>0.01f&&z<limit){
            limit=z;
            if(face)*face=size_t(&t-faces.data());
        }
    }
    return limit;
}

struct AI {
    struct Truck {
        struct Key { float time; Vec cab; float yaw; Vec rider; };
        unsigned driver,id,flag;
        std::vector<Key> keys;
        float time=-1;
        size_t frame=0;
        Vec rider{};
    };
    std::vector<Truck> trucks;
    static bool IsTruck(const Events::Entity& e){
        return e.kind=="AnimatingProp"&&
            e.asset==R"(Assets_Scene_items\02-01\SIL_truckswaves\SIL_truckswaves_skin.amf)";
    }
    const Truck* Ride(unsigned driver) const{
        for(const auto& t:trucks)if(t.driver==driver)return &t;
        return nullptr;
    }
    template<class Actors>
    void ResetTrucks(Actors& actors){
        for(auto& t:trucks){
            t.time=-1;t.frame=0;
            actors[t.id].alive=false;
        }
    }
    template<class Actors>
    void StepTrucks(float dt,Events& events,Actors& actors){
        for(auto& t:trucks){
            auto& body=actors[t.id];
            if(!events.Active(t.id)){
                body.alive=false;t.time=-1;t.frame=0;
                continue;
            }
            if(t.time<0&&!events.Flag(t.flag))continue;
            // Signal pulses last less than a trip. Finish the clip, holding
            // its final frame until the wave controller retires this cab.
            t.time=t.time<0?0.f:std::min(t.time+dt,t.keys.back().time);
            while(t.frame+2<t.keys.size()&&t.keys[t.frame+1].time<t.time)++t.frame;
            const auto& a=t.keys[t.frame];
            const auto& b=t.keys[t.frame+1];
            const float w=(t.time-a.time)/(b.time-a.time);
            auto& cab=events.entities[t.id];
            cab.position=body.origin+a.cab+(b.cab-a.cab)*w;
            body.yaw=a.yaw+std::remainder(b.yaw-a.yaw,6.2831853f)*w;
            body.alive=true;
            t.rider=body.origin+a.rider+(b.rider-a.rider)*w;
        }
    }
    struct State {
        unsigned order=0,action=0,throws=0;
        unsigned greeting=0;
        float greetingDelay=0;
        int strike=-1,barrel=-1,breach=-1,hose=-1;
        bool retire=false,reacted=false,captiveSeen=false;
        float think=0,pause=0,vault=0;
        bool direct=false,clear=false;
        std::vector<unsigned> path; // Back is the next waypoint.
    };

    bool Load(std::istream& input,const Events& events){
        AI data;
        char magic[8];
        if(!input.read(magic,8)||std::memcmp(magic,"ROLLCAI1",8))return false;
        auto read=[&](auto& value){
            return bool(input.read(reinterpret_cast<char*>(&value),sizeof(value)));
        };
        uint32_t count,n,flags;
        if(!read(count)||count!=events.entities.size()||count>4096||
           !read(n)||n>1024||!read(flags)||flags>1024)return false;
        data.graph.resize(n);
        data.orders.resize(count);
        for(unsigned i=0;i<n;++i){
            auto& node=data.graph[i];
            auto& p=node.point;
            uint32_t degree;
            if(!read(p.x)||!read(p.y)||!read(p.z)||
               !(std::abs(p.x)<=1e6f&&std::abs(p.y)<=1e6f&&std::abs(p.z)<=1e6f)||
               !read(degree)||degree>16)return false;
            for(unsigned k=0;k<degree;++k){
                uint32_t j;
                if(!read(j)||j>=n||i==j||node.Has(j))return false;
                node.links.push_back(j);
            }
        }
        for(unsigned i=0;i<n;++i)
            for(auto j:data.graph[i].links)if(!data.graph[j].Has(i))return false;
        for(unsigned i=0;i<count;++i){
            uint32_t length;
            if(!read(length)||length>32||(length&&events.entities[i].kind!="Character"))return false;
            for(unsigned k=0;k<length;++k){
                Order o;
                if(!read(o.kind)||!read(o.arg))return false;
                switch(o.kind){
                case Run:case Walk:case Guard:if(o.arg>=n)return false;break;
                case Vault:if(!events.may||!events.entities[i].hostile||k||o.arg>=n)return false;break;
                case WallJump:
                    o.point=o.arg>>16;o.arg&=65535;
                    if(!events.may||!events.entities[i].hostile||k||o.arg>=n||o.point>2)return false;
                    break;
                case FaceNode:case FaceActor:
                    o.point=o.arg>>16;o.arg&=65535;
                    if(!o.point||o.point>360||o.arg>=(o.kind==FaceNode?n:count))return false;
                    break;
                case TimedBarrel:
                    o.point=o.arg>>12;o.arg&=4095;
                    if(!(o.point&1023)||(o.point&1023)>(o.point>>10)||(o.point>>10)>1000||
                       !events.entities[i].hostile||o.arg>=count||events.entities[o.arg].kind!="DummyTarget")return false;
                    break;
                case Treat:
                    if(events.entities[i].role!="Civilian"||(o.arg&4095)>=count||(o.arg>>12)>=64||
                       events.entities[o.arg&4095].kind!="ScriptedBehaviour")return false;
                    break;
                case Voice:{
                    if(o.arg>=count)return false;
                    const auto& type=events.entities[o.arg].kind;
                    if(events.may){
                        if(type!="PlayAnimBehaviour"&&type!="InteractiveScriptedBehaviour"&&
                           type!="FireChief_2_01"&&type!="FiremanFirescape_2_01"&&o.arg!=i)return false;
                        break;
                    }
                    if(type!="PlayAnimBehaviour"&&type!="PlayLoopedAnimBehaviour"&&
                       type!="MedicHealPlayer"&&type!="InteractiveScriptedBehaviour")return false;
                    break;
                }
                case Flag:case Wake:case OnFlag:if(o.arg>=flags)return false;break;
                case Entity:if(o.arg>=count)return false;break;
                case Saw:
                    if(o.arg>=count||events.entities[o.arg].kind!="BreakableProp"||
                       events.entities[i].role!="SaintsProphetBehaviour")return false;
                    break;
                case Captor:
                    if(o.arg>=count||events.entities[o.arg].kind!="Character"||
                       events.entities[o.arg].hostile||events.entities[i].role!="BangerHostageTaker")return false;
                    break;
                case Canister:
                    o.point=o.arg>>16;o.arg&=65535;
                    if(o.point>=count||events.entities[o.point].kind!="GasCanisterPoint"||
                       o.arg>=count||events.entities[o.arg].kind!="GasCanister"||
                       !events.entities[i].hostile)return false;
                    break;
                case Barrel:case Marker:
                    if(!events.entities[i].hostile||o.arg>=count||events.entities[o.arg].kind!="DummyTarget")return false;
                    break;
                case Vehicle:if(o.arg>=count||events.entities[o.arg].kind!="AnimatingProp")return false;break;
                case Range:if(!o.arg||o.arg>10000)return false;break;
                case Heal:case Cover:if(o.arg||events.entities[i].hostile)return false;break;
                case Die:case OnHit:if(o.arg)return false;break;
                case Hold:if(o.arg)return false;break;
                case Hose:case Chop:case CrewAction:case Team:{
                    const unsigned target=o.arg&4095,signal=o.arg>>12;
                    if(events.entities[i].hostile)return false;
                    if(o.kind==Team){
                        if(target>=flags||signal>flags)return false;
                        break;
                    }
                    if(target>=count)return false;
                    const auto& type=events.entities[target].kind;
                    if(o.kind==CrewAction){
                        if(signal>=64||(type!="InteractiveScriptedBehaviour"&&type!="FiremanFirescape_2_01"&&
                           type!="ScriptedBehaviour"))return false;
                    }else if(signal>=flags||type!=(o.kind==Hose?"FXFire":"BreakableProp"))return false;
                    break;
                }
                case Pause:if(!o.arg||o.arg>60000)return false;break;
                case Post:if(o.arg>=count||events.entities[o.arg].kind!="CharacterSpawnPoint")return false;break;
                default:return false;
                }
                data.orders[i].push_back(o);
            }
        }
        if(input.peek()!=std::char_traits<char>::eof()){
            // Older imports end after orders. Only the October factory map
            // has these eleven paired Cab/enemypos tracks.
            uint32_t size;
            if(events.may||count!=890||!input.read(magic,8)||std::memcmp(magic,"RCTRUCK1",8)||
               !read(size)||size!=11)return false;
            for(unsigned i=0;i<size;++i){
                Truck t;
                uint32_t length;
                if(!read(t.driver)||t.driver>=count||!events.entities[t.driver].hostile||
                   !read(t.id)||t.id>=count||!IsTruck(events.entities[t.id])||
                   !read(t.flag)||t.flag>=flags||!read(length)||length!=62)return false;
                const auto& plan=data.orders[t.driver];
                if(plan.size()!=2||plan[0].kind!=Marker||
                   plan[1].kind!=Vehicle||plan[1].arg!=t.id)return false;
                for(const auto& u:data.trucks)if(t.driver==u.driver||t.id==u.id||t.flag==u.flag)return false;
                t.keys.resize(length);
                static_assert(sizeof(Truck::Key)==32);
                float previous=-1;
                for(auto& k:t.keys){
                    if(!read(k)||!(previous<k.time&&k.time<=5&&std::abs(k.yaw)<=3.142f&&
                       std::abs(k.cab.x)<10000&&std::abs(k.cab.y)<10000&&std::abs(k.cab.z)<10000))return false;
                    const float radius=Length(k.cab-k.rider);
                    if(!(radius>150&&radius<185))return false;
                    previous=k.time;
                }
                if(t.keys.front().time!=0||previous!=5)return false;
                data.trucks.push_back(std::move(t));
            }
            if(input.peek()!=std::char_traits<char>::eof())return false;
        }
        if(input.bad())return false;
        *this=std::move(data);
        return true;
    }

    bool TeamOrders(unsigned i) const{
        if(i<orders.size())for(auto o:orders[i])if(o.kind==Team)return true;
        return false;
    }
    // Events controls spawning, despawning and mission flags. Orders may
    // constrain an actor, but cannot create actors or award mission progress.
    template<class Actor>
    void Step(unsigned id,Actor& a,Events& events,Player& player,float dt,
              Vec feet,Vec eye,Vec aim,const std::vector<Triangle>& faces) const{
        auto& e=events.entities[id];
        a.brain.strike=a.brain.barrel=a.brain.breach=-1;
        a.brain.retire=false;
        a.brain.hose=-1;
        auto& brain=a.brain;
        brain.action=0;
        brain.vault=0;
        if(a.hit>0)brain.reacted=true;
        if(a.stun>0||player.health<=0||!(dt>0&&dt<=.1f))return;
        if(brain.greeting&&((brain.greetingDelay-=dt)<=0)){
            // May 0x23BECC and 0x23E904 check both distance and facing.
            // Keep the speech optional so looking away cannot stop a crew order.
            Vec d=e.position-feet;
            float range=brain.greeting==id?200.f:300.f;
            if(Dot(d,d)<range*range&&Dot(Direction({d.x,0,d.z}),Direction({aim.x,0,aim.z}))>.9659258f){
                events.Voice(brain.greeting);
                brain.greeting=0;
            }
        }
        if(e.role=="BangerHostageTaker"&&(id>=orders.size()||orders[id].empty()))return;
        int victim=-1;
        Vec goal=feet;
        float speed=215;
        bool moving=false,guard=false;
        if(id<orders.size()){
            const auto& plan=orders[id];
            for(;brain.order<plan.size();++brain.order){
                const auto& o=plan[brain.order];
                const auto* next=brain.order+1<plan.size()?&plan[brain.order+1]:nullptr;
                if(o.kind==Hold)return;
                if(o.kind==Voice){
                    if(events.may&&(o.arg==id||events.entities[o.arg].kind=="FiremanFirescape_2_01")){
                        brain.greeting=o.arg;
                        // Finish HeyYou and its delayed WhatThe before AboutTime.
                        brain.greetingDelay=o.arg==id?5.12f:0.f;
                    }else{
                        brain.greeting=0;
                        events.Voice(o.arg);
                    }
                    continue;
                }
                if(o.kind==Treat){
                    // The injured civilian starts the warehouse response
                    // only when a rescued medic can actually reach them.
                    for(unsigned j=0;j<events.entities.size();++j){
                        const auto& medic=events.entities[j];
                        if(medic.role!="MedicForPlayersTeam"||!events.Active(j)||
                           !Near(e.position,medic.position,260))continue;
                        Vec height{0,110,0};
                        if(Visible(e.position+height,medic.position+height,faces)&&
                           events.CrewAction(o.arg&4095,o.arg>>12)){++brain.order;break;}
                    }
                    return;
                }
                if(o.kind==FaceActor||o.kind==FaceNode){
                    Vec target;
                    if(o.kind==FaceNode)target=graph[o.arg].point;
                    else{
                        const auto& entity=events.entities[o.arg];
                        target=entity.kind=="Mainplayer"||entity.kind=="MainPlayerLeader"?feet:entity.position;
                    }
                    Vec d=target-e.position;
                    if(std::hypot(d.x,d.z)<1)continue;
                    const float angle=std::atan2(d.x,d.z);
                    const float turn=std::remainder(angle-a.yaw,6.28318531f);
                    const float limit=o.point*.017453293f*dt;
                    if(std::abs(turn)>limit){
                        a.yaw+=std::copysign(limit,turn);
                        return;
                    }
                    a.yaw=angle;
                    continue;
                }
                if(o.kind==Barrel||o.kind==TimedBarrel){
                    if(next&&next->kind==Flag&&events.Flag(next->arg)){
                        brain.think=0;
                        continue;
                    }
                    if(!e.hostile||!events.Active(o.arg))return;
                    auto d=events.entities[o.arg].position-e.position;
                    a.yaw=std::atan2(d.x,d.z);
                    a.attack-=dt;
                    if(a.attack<=0){
                        brain.barrel=int(o.arg);brain.action=4;
                        if(o.kind==TimedBarrel){
                            // Deterministic per actor and throw, inside the original delay range.
                            unsigned low=o.point&1023,high=o.point>>10;
                            unsigned r=(id*1664525u+(++brain.throws)*1013904223u)>>8;
                            a.attack=(low+r%(high-low+1))*.01f;
                        }else a.attack=4.f+float(id%5);
                    }
                    return;
                }
                if(o.kind==Vault||o.kind==WallJump){
                    const auto& m=e.matrix;
                    Vec from{m[12],m[13],m[14]},to=graph[o.arg].point;
                    if(Length(to-from)>850)return;
                    // Only the entrance crosses a barrier. Resume ordinary
                    // ground collision at the authored landing node.
                    brain.pause+=dt;
                    // May LCA_WallJump 0/1/2 normalized pelvis tracks (cm).
                    // Horizontal travel is fitted to the landing in the walk graph.
                    static constexpr float duration[]={100.f/30,85.f/30,83.f/30};
                    static constexpr float offsets[][10]={
                        {0,350,323,157,291,58,-30,-5,0,0},
                        {0,339,312,151,155,1,-44,-27,-10,0},
                        {0,381,307,138,189,21,-35,0,0,0}};
                    const bool keyed=o.kind==WallJump;
                    float t=std::min(1.f,brain.pause/(keyed?duration[o.point]:1.35f));
                    float y=220*4*t*(1-t);
                    if(keyed){
                        unsigned j=std::min(8u,unsigned(t*9));
                        auto& row=offsets[o.point];
                        y=row[j]+(row[j+1]-row[j])*(t*9-j);
                    }
                    e.position=from+(to-from)*(keyed?std::min(1.f,t/.65f):t)+Vec{0,y,0};
                    a.yaw=std::atan2(to.x-from.x,to.z-from.z);
                    a.motion=1;a.stride=t*3;
                    if(t<1){brain.vault=t;return;}
                    a.walker.Reset(to,faces);
                    e.position=a.walker.feet;
                    brain.pause=0;
                    continue;
                }
                if(o.kind>=Saw){
                    if(o.kind==Die){brain.retire=true;return;}
                    if(o.kind==Wake){
                        if(!brain.reacted&&!events.Flag(o.arg))return;
                    }else if(o.kind==OnFlag||o.kind==OnHit){
                        // Attack as usual until the branch becomes active.
                        if(o.kind==OnFlag?!events.Flag(o.arg):!brain.reacted)break;
                    }else if(o.kind==Range){
                        if(Length(feet-e.position)>float(o.arg))return;
                    }else if(o.kind==Heal){
                        if(!Near(e.position,feet,210)||player.health>=100||
                           !Visible(e.position+Vec{0,130,0},eye,faces))return;
                        a.yaw=std::atan2(feet.x-e.position.x,feet.z-e.position.z);
                        brain.action=6;
                        player.health=100;
                    }else if(o.kind==Cover){
                        a.attack-=dt;
                        if(a.attack<=0){
                            brain.strike=CoverTarget(e.position,events,faces);
                            if(brain.strike>=0){
                                brain.action=1;
                                Vec d=events.entities[brain.strike].position-e.position;
                                a.yaw=std::atan2(d.x,d.z);
                            }
                            a.attack=brain.strike>=0?.9f:.4f;
                        }
                        return;
                    }else if(o.kind==Marker||o.kind==Vehicle){
                        // A marker is an actual decoy, not a firing post.
                        // Never redirect its shot, swing or throw to the player.
                        if(next&&next->kind==Vehicle&&!events.Active(next->arg))return;
                        bool scripted=next&&next->kind==OnFlag;
                        if(scripted&&events.Flag(next->arg))continue;
                        if(o.kind==Marker&&(scripted||!brain.reacted||Ride(id))){
                            if(!events.Active(o.arg))return;
                            goal=events.entities[o.arg].position;
                            Vec d=goal-e.position;
                            a.yaw=std::atan2(d.x,d.z);
                            bool brute=e.role=="BurnersBruteBehaviour";
                            if(brute&&!Near(e.position,goal,135)){moving=true;break;}
                            a.attack-=dt;
                            if(a.attack<=0&&Visible(e.position+Vec{0,130,0},goal+Vec{0,80,0},faces)){
                                bool thrower=e.role=="BurnersBlazerBehaviour";
                                a.attack=brute?1.1f:thrower?2.6f:1.45f;
                                brain.action=brute?3u:thrower?4u:1u;
                                if(thrower)brain.barrel=int(o.arg);
                            }
                            return;
                        }
                    }else if(o.kind==Captor&&!events.Active(o.arg)&&!brain.captiveSeen){
                        // Separate wave controllers can activate the two
                        // actors on different ticks. Do not chase early.
                        return;
                    }else if(events.Active(o.arg)){
                        const auto& target=events.entities[o.arg];
                        goal=o.kind==Canister?events.entities[o.point].position:target.position;
                        auto d=goal-e.position;
                        a.yaw=std::atan2(d.x,d.z);
                        if(o.kind==Captor){
                            brain.captiveSeen=true;
                            if(!Near(e.position,goal,92)){
                                moving=true;
                                break;
                            }
                            // Hold the captive and face the player. Only the
                            // event controller can release the captive.
                            a.yaw=std::atan2(feet.x-e.position.x,feet.z-e.position.z);
                            return;
                        }
                        if(o.kind==Saw){
                            if(!Near(e.position,goal,125)){
                                moving=true;
                                break;
                            }
                            if(!Visible(e.position+Vec{0,100,0},goal+Vec{0,100,0}-Direction(d)*12,faces))return;
                            if(brain.pause==0)brain.action=3;
                            brain.pause+=dt;
                            if(brain.pause>=1.5f){brain.breach=int(o.arg);brain.pause=0;}
                            return;
                        }
                        if(o.kind==Canister){
                            if(!Near(e.position,goal,105)){
                                moving=true;
                                break;
                            }
                            Vec playerRay=feet-e.position;
                            a.yaw=std::atan2(playerRay.x,playerRay.z);
                            a.attack-=dt;
                            if(a.attack>0)return;
                            a.attack=.4f;
                            if(Length(playerRay)>2600||!Visible(e.position+Vec{0,155,0},eye,faces))return;
                            brain.breach=int(o.arg);
                            brain.barrel=-2;
                            brain.action=4;
                            a.attack=3;
                            ++brain.order;
                            brain.think=0;
                            return;
                        }
                    }
                    brain.think=0;
                    goal=feet;
                    continue;
                }
                if(o.kind>=Hose&&o.kind<=Chop){
                    const unsigned target=o.arg&4095,signal=o.arg>>12;
                    if(o.kind==Team){
                        if(!events.Flag(target)&&(!signal||!events.Flag(signal-1))){
                            // 3-01's separate police waves wait for recruitment
                            // unless the scene has already ordered a move.
                            if(e.role=="CopForPlayersTeam"&&!events.Operated(id))return;
                            // Give a recruited firefighter room to work without
                            // parking in the middle of the first-person view.
                            if(e.role=="FiremanForPlayersTeam"&&events.Operated(id)){
                                Vec ahead=Direction({aim.x,0,aim.z});
                                Vec side{ahead.z,0,-ahead.x};
                                Vec offset=e.position-feet;
                                float lateral=Dot(offset,side);
                                if(Near(e.position,feet,165)&&Dot(offset,ahead)>-35&&std::abs(lateral)<85){
                                    if(lateral<0)side=side*-1;
                                    brain.path.clear();brain.direct=true;
                                    Advance(a,e.position,dt,e.position+side*90,180,faces);
                                    brain.think=0;
                                    return;
                                }
                                Follow(id,a,events,dt,feet,faces,155);
                            }else Follow(id,a,events,dt,feet,faces);
                            return;
                        }
                    }else if(o.kind==CrewAction){
                        // RescueStart dispatches the opening interaction once.
                        // Do not run its group on spawn or on the next tick.
                        if(events.RescueAction(id,target)){
                            if(!events.Operated(id))return;
                        }else if(!events.CrewAction(target,signal))return;
                    }else if(events.Active(target)&&!events.Flag(signal)){
                        const Vec d=events.entities[target].position-e.position;
                        a.yaw=std::atan2(d.x,d.z);
                        if(o.kind==Hose){
                            brain.hose=int(target);
                            return;
                        }
                        // A door stays intact until the fireman reaches it.
                        if(std::hypot(d.x,d.z)>265||std::abs(d.y)>155){
                            goal=events.entities[target].position;moving=true;
                            break;
                        }
                        if(brain.pause==0)brain.action=5;
                        brain.pause+=dt;
                        if(brain.pause<2)return;
                        brain.breach=int(target);
                        brain.pause=0;
                    }else if(o.kind==Hose&&events.Active(target)){
                        events.Quench(target);
                    }
                    brain.think=0;
                    continue;
                }else if(o.kind==Pause){
                    brain.pause+=dt;
                    if(brain.pause<o.arg*.001f)return;
                    brain.pause=0;
                }else if(o.kind==Flag){
                    if(!events.Flag(o.arg))return;
                }else if(o.kind==Entity){
                    if(events.Active(o.arg)&&!(next&&next->kind==OnFlag&&events.Flag(next->arg))){
                        const auto& target=events.entities[o.arg];
                        if(!e.hostile||target.kind!="Character")return;
                        victim=int(o.arg);
                        goal=target.position;eye=goal+Vec{0,115,0};
                        break;
                    }
                }else{
                    goal=o.kind==Post?events.entities[o.arg].position:graph[o.arg].point;
                    guard=o.kind==Guard||o.kind==Post;
                    if(!Near(e.position,goal,guard?85.f:42.f)){
                        moving=true;
                        speed=o.kind==Walk?108.f:245.f;
                        break;
                    }
                    if(guard)break;
                }
                brain.think=0;
                goal=feet;
            }
        }
        if(!e.hostile&&!moving)return;
        if(!moving&&victim<0)goal=feet;
        const auto delta=goal-e.position;
        float distance=Length(delta);
        // Weapon range, damage and timing are port approximations. Keep
        // throwers and shooters at range, and cleaver/chainsaw roles close.
        bool shooter=e.role=="BurnersBangerBehaviour"||e.role=="SaintsAvengerBehaviour"||
                     e.role=="BangerHostageTaker";
        bool thrower=e.role=="BurnersBlazerBehaviour";
        float reach=shooter?1650.f:thrower?1050.f:140.f;
        // May's assault waves enter from beyond normal detection range.
        // Let them close on the assigned target once their vault ends.
        const bool assault=events.may&&id<orders.size()&&!orders[id].empty()&&
                           (orders[id][0].kind==Vault||orders[id][0].kind==WallJump);
        // Several May brutes are explicitly sent after a firefighter at
        // the far end of the yard. The player detection radius is irrelevant.
        if(!moving&&((distance>1800&&!assault&&victim<0)||std::abs(delta.y)>(shooter||thrower?750.f:260.f)))return;
        brain.think-=dt;
        if(brain.think<=0){
            brain.think=.35f+.03f*float(id%6);
            brain.clear=!moving&&Visible(e.position+Vec{0,130,0},eye,faces);
            if(moving||(!guard&&(!brain.clear||distance>reach*.79f))){
                Plan(brain,e.position,goal,faces);
            }
        }
        bool pursue=moving||(!guard&&(!brain.clear||distance>reach*.79f));
        if(pursue)Advance(a,e.position,dt,goal,speed,faces);
        else a.yaw=std::atan2(delta.x,delta.z);
        if(moving)return;
        a.attack-=dt;
        if(a.attack<=0&&distance<reach&&brain.clear){
            // Always check again at impact, including newly closed doors.
            if(!Visible(e.position+Vec{0,130,0},eye,faces)){
                brain.clear=false;
                brain.think=0;
                return;
            }
            a.attack=shooter?1.45f:thrower?2.6f:1.1f;
            brain.action=shooter?1u:thrower&&distance>420&&victim<0?4u:3u;
            if(victim>=0)brain.strike=victim;
            else if(thrower&&distance>420)brain.barrel=-2;
            else if(player.Damage(shooter?7.f:12.f,Dot(aim,Direction({delta.x,0,delta.z}))<-.2f)){
                player.hurtX=-delta.x;player.hurtZ=-delta.z;
            }
        }
    }

    template<class Actor>
    void Follow(unsigned id,Actor& a,Events& events,float dt,Vec feet,
                const std::vector<Triangle>& faces,float distance=65) const{
        auto& e=events.entities[id];
        a.brain.action=0;
        if(e.hostile||a.stun>0||!(dt>0&&dt<=.1f))return;
        auto& brain=a.brain;
        if(Near(e.position,feet,distance)&&Visible(e.position+Vec{0,90,0},feet+Vec{0,90,0},faces)){
            brain.think=0;
            return;
        }
        brain.think-=dt;
        if(brain.think<=0){
            brain.think=.24f;
            Plan(brain,e.position,feet,faces);
        }
        float speed=std::max(events.strafeSpeed,events.forwardSpeed);
        Advance(a,e.position,dt,feet,speed,faces);
    }

private:
    enum : unsigned {Saw=14,Captor,Wake,Die,Canister,Heal,Cover,Marker,Vehicle,Range,OnFlag,OnHit};
    enum : unsigned {Run=1,Walk,Flag,Entity,Hold,Guard,Post,Barrel,Pause,Hose,Team,CrewAction,Chop};
    enum : unsigned {Vault=26,Voice=27,Treat=28,FaceNode=29,FaceActor=30,TimedBarrel=31,WallJump=32};
    struct Order {uint32_t kind,arg,point=0;};
    struct Node {
        Vec point{};
        std::vector<unsigned> links;
        bool Has(unsigned j)const{return std::find(links.begin(),links.end(),j)!=links.end();}
    };
    std::vector<Node> graph;
    std::vector<std::vector<Order>> orders;

    static bool Near(Vec a,Vec b,float radius){
        auto d=b-a;
        return std::abs(d.y)<95&&d.x*d.x+d.z*d.z<=radius*radius;
    }
    static bool Visible(Vec from,Vec to,const std::vector<Triangle>& faces){
        const auto ray=to-from;
        const auto len=Length(ray);
        return Trace(from,Direction(ray),len,faces)>=len;
    }
    static int CoverTarget(Vec from,const Events& events,const std::vector<Triangle>& faces){
        int target=-1;
        float closest=1650;
        for(unsigned j=0;j<events.entities.size();++j){
            const auto& other=events.entities[j];
            if(!other.hostile||!events.Active(j)||other.role=="BangerHostageTaker")continue;
            float distance=Length(other.position-from);
            if(distance<closest&&Visible(from+Vec{0,130,0},other.position+Vec{0,110,0},faces)){
                target=int(j);
                closest=distance;
            }
        }
        return target;
    }
    static bool WalkLine(Vec a,Vec b,const std::vector<Triangle>& faces){
        Vec d=b-a;
        if(std::abs(d.y)>95+std::hypot(d.x,d.z)*.65f)return false;
        Vec side=Direction({d.z,0,-d.x})*25;
        // Walkers are 26cm in radius. An unobstructed head-height
        // sightline is insufficient to walk past railings and corners.
        a.y+=58;b.y+=58;
        return Visible(a,b,faces)&&Visible(a+side,b+side,faces)&&Visible(a-side,b-side,faces);
    }
    void Plan(State& brain,Vec from,Vec goal,const std::vector<Triangle>& faces)const{
        brain.path.clear();
        brain.direct=WalkLine(from,goal,faces);
        if(!brain.direct)Route(brain,from,goal,faces);
    }
    template<class Actor>
    void Advance(Actor& a,Vec& position,float dt,Vec goal,float speed,
                 const std::vector<Triangle>& faces)const{
        auto& brain=a.brain;
        while(!brain.path.empty()&&Near(position,graph[brain.path.back()].point,35))
            brain.path.pop_back();
        if(!brain.path.empty())goal=graph[brain.path.back()].point;
        if(!brain.direct&&brain.path.empty()){
            // Landing can restore a temporarily lost walk link. Continue
            // falling even while the planner has no horizontal route.
            a.walker.Step(dt,0,0,false,faces);
            position=a.walker.feet;
            return;
        }
        Vec toward=goal-position;
        a.yaw=std::atan2(toward.x,toward.z);
        auto dir=Direction({toward.x,0,toward.z});
        a.walker.Step(dt,dir.x*speed,dir.z*speed,false,faces);
        float travel=Length(a.walker.feet-position);
        if(travel>.01f)a.motion=std::min(1.f,a.motion+16*dt);
        a.stride=std::fmod(a.stride+travel/42.f,4.f);
        position=a.walker.feet;
    }
    int Nearest(Vec p,const std::vector<Triangle>& faces)const{
        std::vector<std::pair<float,unsigned>> candidates;
        for(unsigned i=0;i<graph.size();++i){
            // Isolated pose markers may be closer than the street junction
            // but cannot serve as an endpoint for walking directions.
            if(graph[i].links.empty())continue;
            Vec d=graph[i].point-p;
            if(std::abs(d.y)<240&&Dot(d,d)<1500*1500)candidates.emplace_back(Dot(d,d),i);
        }
        auto count=std::min<size_t>(6,candidates.size());
        std::partial_sort(candidates.begin(),candidates.begin()+count,candidates.end());
        for(size_t i=0;i<count;++i){
            unsigned j=candidates[i].second;
            if(WalkLine(p,graph[j].point,faces))return int(j);
        }
        return -1;
    }
    void Route(State& state,Vec from,Vec goal,const std::vector<Triangle>& faces)const{
        int start=Nearest(from,faces);
        if(start<0)return;
        int finish=Nearest(goal,faces);
        if(finish<0)return;
        // Dijkstra with centimetre edge costs. The authored links guide
        // the route, while Walker still enforces collision on every step.
        using Edge=std::pair<float,unsigned>;
        std::priority_queue<Edge,std::vector<Edge>,std::greater<Edge>> queue;
        std::vector<float> cost(graph.size(),1.e10f);
        std::vector<int> prev(graph.size(),-1);
        cost[start]=0;
        queue.emplace(0.f,unsigned(start));
        while(!queue.empty()){
            auto [distance,i]=queue.top();
            queue.pop();
            if(i==unsigned(finish)){
                for(int j=finish;j>=0;j=prev[j])state.path.push_back(unsigned(j));
                // Replanning between nodes must not turn the walker back
                // toward the previous corner if the next is accessible.
                while(state.path.size()>1&&WalkLine(from,graph[state.path[state.path.size()-2]].point,faces))
                    state.path.pop_back();
                return;
            }
            if(distance>cost[i])continue;
            for(auto j:graph[i].links){
                float d=distance+Length(graph[j].point-graph[i].point);
                if(d>=cost[j])continue;
                // The graph predates movable props and closed doors. Recheck
                // only departures at the current junction, not every edge
                // in the map, so a blocked shortcut can use another branch.
                if(i==unsigned(start)&&!WalkLine(graph[i].point,graph[j].point,faces))continue;
                prev[j]=int(i);
                cost[j]=d;
                queue.emplace(d,j);
            }
        }
    }
};
}
