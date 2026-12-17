#pragma once
// Headless prototype playthroughs on private, converted discs. The planner
// explores copies of the real Walker. Only player controls move the live one.
#include "xbe_roll_call.h"
#include <cstdio>
#include <set>
#include <stdexcept>
#include <tuple>

struct Play {
    using Vec=roll_call::Vec;
    using Walker=roll_call::Walker;
    using Events=roll_call::Events;
    static constexpr float dt=1.f/30;
    roll_call::Map m;
    roll_call::Game& g=m.game;
    Events& e=g.events;
    roll_call::Player& p=g.player;
    Vec& feet=m.walker.feet;
    int tick=0,shots=0;
    std::set<unsigned> cues,mounted;
    bool crouch=false,crouchHeld=false;
    float range=3000;

    Play(const std::filesystem::path& maps,const char* label,bool may=false){
        auto path=(maps/(may?"may":"october")/(std::string(label)+".rcmap")).string();
        if(!m.Load(path.c_str())||!m.LoadGame({label,path.c_str(),roll_call::Kind::Mission,may}))
            throw std::runtime_error("Could not load "+path);
        for(int i=0;i<2000&&(!e.ready||m.cine.active||i<30);++i)step(feet);
        require(e.ready&&!m.cine.active&&!m.start,"Initial spawn");
    }
    void require(bool ok,const char* action) const{
        if(ok)return;
        std::fprintf(stderr,"FAIL %s at %.1fs (%.0f %.0f %.0f) cp%u hp%.0f outcome%d\n",
                     action,tick*dt,feet.x,feet.y,feet.z,m.start,p.health,int(e.outcome));
        throw std::runtime_error(action);
    }
    void complete(const char* level) const{
        require(e.outcome==Events::Outcome::Complete&&p.health>0,"Mission outcome");
        std::printf("PASS %s %.1fs %d shots hp%.0f cp%u exit (%.0f %.0f %.0f)\n",
                    level,tick*dt,shots,p.health,m.start,feet.x,feet.y,feet.z);
    }
    // Pick a visible hostile, withholding fire near allies and hostages.
    bool aimAtEnemy(Vec eye,Vec& aim) const{
        float best=range;
        for(auto i:g.people){
            if(!g.actors[i].alive||!e.Active(i)||!e.entities[i].hostile)continue;
            auto offset=e.entities[i].position+Vec{0,137,0}-eye;
            auto dist=Length(offset);
            if(dist>=best||dist<=15)continue;
            auto ray=Direction(offset);
            if(Trace(eye,ray,dist,m.faces)<dist)continue;
            bool clear=true;
            for(auto j:g.people){
                if(!g.actors[j].alive||!e.Active(j)||e.entities[j].hostile||int(j)==g.carried)continue;
                for(float y:{36.f,88.f,137.f,171.f}){
                    auto to=e.entities[j].position+Vec{0,y,0}-eye;
                    auto along=Dot(to,ray);
                    if(along>=-20&&along<dist&&Length(to-ray*along)<54)clear=false;
                }
            }
            if(clear){best=dist;aim=ray;}
        }
        return best<range;
    }
    // Same update order, speed limits, crouch clearance and interaction
    // edges as RollCallUi. No direct actor, damage or mission state changes.
    bool step(Vec target,int use=0,int door=0){
        if(e.outcome==Events::Outcome::Complete)return false;
        ++tick;
        if(m.cine.active){
            m.waitRelease=!m.cine.Step(dt,e);
            return true;
        }
        if(m.waitRelease){m.waitRelease=false;return true;}
        e.Step(dt,feet,m.walker.height);
        m.cine.Step(0,e);
        g.SyncDoors(m.faces,m.walker);
        m.SetCheckpoint(e.checkpoint);
        require(e.initialized&&p.health>0&&e.outcome!=Events::Outcome::Failed,"Mission running");
        if(e.outcome==Events::Outcome::Complete)return false;
        if(!e.ready||m.cine.active)return true;
        auto delta=target-feet;
        delta.y=0;
        auto aim=Direction(delta);
        const auto eye=feet+Vec{0,g.eyeHeight,0};
        roll_call::PlayerInput input;
        bool pulse=tick%2==0;
        if(use>0)aim=Direction(g.Target(unsigned(use))-eye);
        else if(door>0){
            if(e.Hittable(unsigned(door))){
                aim=Direction(g.Target(unsigned(door))-eye);
                input.fire=pulse;
            }
            for(auto& d:g.doors)if(d.id==unsigned(door)){
                aim=Direction((d.lower.a+d.lower.c)*.5f-eye);
                input.fire=pulse;
            }
        }else if(pulse)input.fire=aimAtEnemy(eye,aim);
        input.reload=pulse&&!input.fire&&p.ammo<8;
        // If headroom forced the player down, release the key between
        // attempts to stand. Tick only responds to a rising edge.
        input.crouch=!crouchHeld&&p.crouched!=crouch;
        crouchHeld=input.crouch;
        bool attack=p.Tick(dt,input);
        if(attack)++shots;
        float yaw=std::atan2(aim.x,aim.z);
        float pitch=std::clamp(std::asin(std::clamp(aim.y,-1.f,1.f)),-1.48f,1.48f);
        float sy=std::sin(yaw),cy=std::cos(yaw),cp=std::cos(pitch);
        float f=(delta.x*sy+delta.z*cy)/(dt*e.forwardSpeed);
        float s=(delta.x*cy-delta.z*sy)/(dt*e.strafeSpeed);
        float k=std::max(1.f,std::hypot(f,s));
        f/=k;s/=k;
        auto before=feet;
        g.Move(m.walker,dt,f,s,sy,cy,m.faces);
        require(Length(feet-before)<65,"Continuous player movement");
        g.Step(dt,feet,{sy*cp,std::sin(pitch),cy*cp},use<0||(use>0&&pulse),attack,m.faces);
        for(const auto& truck:g.ai.trucks){
            if(!g.actors[truck.driver].alive)continue;
            require(g.actors[truck.id].alive&&truck.time>=0&&truck.time<=truck.keys.back().time,
                    "Active truck animation");
            require(Length(e.entities[truck.driver].position-truck.rider)<.1f,"Rider follows animated seat");
            if(truck.time>0&&truck.time<truck.keys.back().time)mounted.insert(truck.id);
        }
        m.LiftStep(dt);
        g.SyncDoors(m.faces,m.walker);
        for(const auto& cue:e.cues)cues.insert(cue.id);
        e.cues.clear();
        return true;
    }
    void wait(int frames){for(int n=0;n<frames&&step(feet);++n){}}
    void interact(unsigned id){
        for(int n=0;n<10&&!e.Operated(id);++n)if(!step(feet,int(id)))break;
        require(e.Operated(id),"Interact");
    }
    void shoot(unsigned id){
        require(e.Active(id),"Active barrier");
        for(int n=0;n<160&&e.Active(id);++n)if(!step(feet,0,int(id)))break;
        require(!e.Active(id),"Shoot barrier");
    }
    void shootButton(unsigned id){
        for(int n=0;n<160&&e.Hittable(id);++n)if(!step(feet,0,int(id)))break;
        require(e.Operated(id),"Shoot button");
    }
    void drop(){
        require(g.carried>=0,"Carrying");
        step(feet,-1);
        require(g.carried<0,"Set down");
    }
    // Bounded weighted A* on copies of the current contact state. Return
    // the closest approach if a door, drop or occupied goal blocks arrival.
    std::vector<Vec> plan(Vec goal,float near,float cell) const{
        struct Point {Walker sim;int prev;float cost;};
        auto key=[&](Vec v){return std::make_tuple(int(std::round(v.x/cell)),
            int(std::round(v.y/50)),int(std::round(v.z/cell)));};
        std::vector<Point> table;
        std::set<std::tuple<int,int,int>> seen;
        std::priority_queue<std::pair<float,int>> open;
        table.push_back({m.walker,-1,0});
        open.push({0,0});
        int answer=0;
        float best=1e9f;
        while(!open.empty()&&seen.size()<5000){
            int i=open.top().second;
            open.pop();
            Walker w=table[i].sim;
            if(!seen.insert(key(w.feet)).second)continue;
            float delta=Length(w.feet-goal);
            if(delta<best){best=delta;answer=i;}
            if(delta<near)break;
            for(int k=0;k<8;++k){
                const float a=k*3.14159265f/4;
                Walker next=w;
                for(int j=0;j<3;++j)next.Step(dt,cell*10*std::cos(a),cell*10*std::sin(a),false,m.faces);
                Vec q=next.feet;
                if(Length(q-w.feet)>151||seen.count(key(q)))continue;
                float cost=table[i].cost+cell;
                open.push({-cost-Length(goal-q)*1.5f,int(table.size())});
                table.push_back({std::move(next),i,cost});
            }
        }
        std::vector<Vec> route;
        for(int i=answer;i>0;i=table[i].prev)route.push_back(table[i].sim.feet);
        std::reverse(route.begin(),route.end());
        return route;
    }
    bool go(Vec goal,float near=50){
        for(int n=0;n<4&&Length(feet-goal)>near;++n){
            auto route=plan(goal,near,n?28.f:39.f);
            if(route.empty())break;
            for(auto q:route){
                for(int j=0;j<8&&std::hypot(q.x-feet.x,q.z-feet.z)>3;++j)
                    if(!step(q))return false;
                if(Length(feet-q)>72)break;
            }
            if(Length(route.back()-goal)>near)break;
        }
        return true;
    }
    void walk(std::initializer_list<Vec> points){for(auto q:points)if(!go(q))break;}
};
