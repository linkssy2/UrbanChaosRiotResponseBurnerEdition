#pragma once
#include "xbe_roll_call_ai.h"
#include "xbe_roll_call_fire_escape.h"
#include "xbe_roll_call_deaths.h"

namespace roll_call {
inline const char* WeaponName(unsigned weapon){
    switch(weapon){
    case Player::Pistol:return "Handgun";
    case Player::Rifle:return "Assault rifle";
    case Player::Shotgun:return "Shotgun";
    case Player::MachinePistol:return "Machine pistol";
    case Player::Bat:return "Bat";
    case Player::Cleaver:return "Cleaver";
    case Player::Molotov:return "Molotov";
    case Player::PipeBomb:return "Pipe bomb";
    case Player::CS:return "CS gas";
    case Player::Riot:return "Riot grenade";
    case Player::Taser:return "Taser";
    default:return "Equipment";
    }
}

struct Game {
    // Same order as the original GCA regional actions in RCHIT001.
    enum HitRegion : unsigned { HitChest, HitLeftArm, HitLeftLeg, HitRightArm, HitRightLeg, QuickHit, HitHead };
    struct Actor {
        Vec origin{};
        Walker walker;
        AI::State brain{};
        unsigned action=0;
        float sinceAction=100;
        unsigned hitLane=0;
        unsigned headPellets=0,legPellets=0;
        float hitTime=0;
        bool escort=false,spraying=false;
        float water=0;
        float hp=100,attack=.7f,stun=0,hit=0,yaw=0,stride=0,motion=0;
        bool alive=false;
    };
    struct Throw {
        Vec pos,velocity;
        float life,damage;
        unsigned item;
        bool enemy=false,resting=false;

        // May InitMolotov 0x224588 reads 0x5220d0. October 0x20be8c uses
        // a different acceleration for bottles than the grenade integrator.
        static float Gravity(bool may){return may?1000.f:980.f;}
        static Vec Launch(Vec aim){
            // October 0x203018. Maximum speed at a 0.75 radian pitch.
            float pitch=std::asin(std::clamp(aim.y,-1.f,1.f));
            float bonus=pitch>.75f?std::max(0.f,(1.2f-pitch)/.45f):
                        pitch>0?pitch/.75f:std::max(-.5f,pitch);
            return aim*(1500+500*bonus);
        }
        bool Advance(float dt,bool may,const std::vector<Triangle>& faces){
            const bool bottle=item==Player::Molotov;
            // Bound integration error at low FPS, sweeping each segment
            // against the current map geometry, including gates and lifts.
            for(float remaining=std::min(dt,life);remaining>0&&!resting;){
                const float h=std::min(remaining,1.f/60);
                remaining-=h;
                // October 0x205950 and 0x531df0. Only grenades have drag.
                if(!bottle)velocity=velocity*(1-.5f*h);
                velocity.y-=(bottle?Gravity(may):1000.f)*h;
                if(ItemContact(pos,velocity,h,faces,bottle,resting)){
                    life=0;return true;
                }
            }
            life-=dt;
            if(life>.00001f)return false;
            life=0;
            return !bottle; // A missed bottle expires without igniting midair.
        }
    };
    struct Gas {Vec pos;float life=31,pulse=0;};
    std::vector<Gas> clouds;
    Events events;
    AI ai;
    Deaths deaths;
    int carried=-1;
    struct Fire {Vec center;float life;};
    std::vector<Fire> fires;
    struct Burst {Vec center;int preset;float age,lifetime;Vec normal;};
    std::vector<Burst> bursts;
    void BurstAt(Vec p,int preset,Vec normal={}){
        if(events.emitters.empty()||bursts.size()>=32)return;
        float life=0;
        for(const auto& fx:events.emitters)if(Events::PresetGroup(fx.id)==preset)
            life=std::max(life,fx.data[3]+fx.data[25]);
        if(life>0)bursts.push_back({p,preset,0,life,normal});
    }
    // Bullet::DoImpactEffects uses the collision material, independent of
    // the firing weapon. Unassigned materials have no particle layers.
    struct Surface {unsigned material=255;Vec normal{};};
    void SurfaceImpact(Vec at,Surface surface){
        auto spawn=[&](int preset){BurstAt(at+surface.normal*.8f,preset,surface.normal);};
        switch(surface.material){
        case 1:spawn(Events::GreyDust);spawn(Events::Concrete);spawn(Events::SmallFlame);break;
        case 2:case 22:spawn(Events::Sparks);spawn(Events::SmallFlame);break;
        case 3:spawn(Events::Wood);break;
        case 4:spawn(Events::GreyDust);spawn(Events::Sparks);spawn(Events::SmallFlame);break;
        case 5:spawn(Events::Dust);spawn(Events::Concrete);spawn(Events::SmallFlame);break;
        case 255:spawn(Events::Dust);break; // legacy maps and dynamic objects
        }
    }
    Vec previousFeet{};
    bool nearFire=false,shieldRaised=false,walking=false;
    float stepDistance=0;
    float flameClock=0,heat=0;
    ActorSample Sample(unsigned id,const ActorPose& pose)const{
        const auto& body=actors[id];
        const float progress=body.sinceAction*pose.attack;
        // One-shots include the last key. Loops wrap sample 3 to 0.
        if(pose.special==ActorPose::Vault&&body.brain.vault>0)return {3,3*body.brain.vault,1};
        // Keep the hose, an injured civilian and a released bottle in their
        // scripted poses. The remaining actors can flinch mid-stride.
        if(body.hitLane>=4&&body.hitLane-4<deaths.hitRates.size()&&!body.spraying&&
           !(pose.special==ActorPose::Injured&&!body.escort&&!events.WaitingForRescue(id))&&
           !(pose.special==ActorPose::Molotov&&body.action==4&&progress<1)){
            const float t=body.hitTime*deaths.hitRates[body.hitLane-4];
            // Original recoil peaks well before one third of a clip.
            const bool quick=body.hitLane>=4+QuickHit;
            const float a=quick?.05f:.125f,b=quick?.375f:.5f;
            float frame=t<a?t/a:t<b?1+(t-a)/(b-a):2+(t-b)/(1-b);
            if(t<1)return {body.hitLane,frame,std::min(1.f,(1-t)*8)};
        }
        if(body.action&&pose.attack>0&&progress<1&&
           (pose.special!=ActorPose::Molotov||body.action==4))return {2,3*progress,1};
        if(body.motion>0&&!body.spraying)return {0,body.stride,body.motion};
        const bool justShot=(body.action==1||body.action==2)&&body.sinceAction<1.5f;
        const bool special=(pose.special==ActorPose::Hose&&body.spraying)||
            (pose.special==ActorPose::Injured&&!body.escort&&!events.WaitingForRescue(id))||
            (pose.special==ActorPose::Aim&&(body.brain.clear||justShot))||
            (pose.special==ActorPose::Heal&&body.action==6&&progress<1.3f)||
            (pose.special==ActorPose::Molotov&&body.brain.clear);
        return {special?3u:1u,4*std::fmod(flameClock*(special?pose.loop:pose.idle)+.173f*id,1.f),1};
    }
    std::vector<unsigned> escapeProps;
    static int EscapeFlag(const Events::Entity& e,unsigned id){
        if(e.kind!="AnimatingProp"&&e.kind!="ButtonProp")return -1;
        if(e.asset.starts_with("Assets_Scene_items\\02-01\\SIS_Fire_")){
            if(id==105||id==108)return 15;
            if(id==789||id==837)return 50;
        }else if(e.asset.starts_with("Assets_Scene_items\\04-01\\SIS_Fire_")){
            if(id==495)return 26;
            if(id==340||id==341)return 24;
        }
        return -1;
    }
    void FireStep(float dt,Vec feet,const std::vector<Triangle>& faces){
        flameClock+=dt;
        bool exposed=false;
        bool audible=false;
        auto hear=[&](Vec at){
            if(audible)return;
            Vec from=feet+Vec{0,eyeHeight,0},ray=at-from;
            float d=Length(ray);
            if(d<=(nearFire?750:600)&&(d<1||Trace(from,Direction(ray),d,faces)+20>=d))audible=true;
        };
        for(auto i:people){
            auto& a=actors[i];
            a.spraying=false;
            if(!a.alive||!events.Active(i)||a.brain.hose<0||a.stun>0)continue;
            const unsigned id=unsigned(a.brain.hose);
            if(!events.Active(id))continue;
            Vec from=events.entities[i].position+Vec{0,110,0};
            Vec ray=events.entities[id].position-from;
            float len=Length(ray);
            // The far forecourt assignment sprays across two pump lanes.
            if(len>1900||Trace(from,Direction(ray),len,faces)+20<len)continue;
            a.spraying=true;
            actors[id].water+=dt;
            if(actors[id].water>=5)events.Quench(id);
        }
        for(auto id:hazards){
            if(!events.Active(id)){actors[id].water=0;continue;}
            const auto& e=events.entities[id];
            Vec d=feet+Vec{0,40,0}-e.position;
            Vec size=e.fireSize;
            hear(e.position);
            float scale=std::max(.2f,1-actors[id].water*.18f);
            if(std::abs(d.x)<size.x*.5f*scale&&std::abs(d.z)<size.z*.5f*scale&&
               std::abs(d.y)<size.y*.5f+40)exposed=true;
        }
        for(auto& fire:fires){
            fire.life-=dt;
            if(fire.life>0)hear(fire.center);
            if(fire.life>0&&Length(feet-fire.center)<95)exposed=true;
        }
        std::erase_if(fires,[](const auto& f){return f.life<=0;});
        if(audible!=nearFire){nearFire=audible;events.Cue(audible?FireNear:FireFar);}
        heat=exposed?heat+dt:0;
        if(heat>=.5f){player.Damage(4,false);heat-=.5f;}
        if(events.landingZone<0)return;
        auto center=events.entities[events.landingZone].position;
        auto inside=[&](Vec p){
            auto d=p-center;
            auto size=events.landingSize;
            return std::abs(d.x)<=size.x&&std::abs(d.y)<=size.y&&std::abs(d.z)<=size.z;
        };
        bool burning=false;
        for(auto i:hazards)if(events.Active(i)&&inside(events.entities[i].position))burning=true;
        for(auto& fire:fires)if(inside(fire.center))burning=true;
        events.LandingFire(burning);
    }
    Player player;
    std::vector<Actor> actors;
    std::vector<unsigned> people,buttons,pickups,hazards;
    struct Door {
        unsigned id;
        Triangle lower,upper;
        bool closed=false;
    };
    std::vector<Door> doors;
    struct Lift {
        static constexpr unsigned cab=382,passenger=353;
        static constexpr float duration=8.466667f;
        size_t face=0;
        bool called=false;
        float time=0;
        bool Riding() const{return time>0&&time<duration;}
    } lift;
    std::vector<unsigned> solid;
    FireEscape escape;
    void SyncDoors(std::vector<Triangle>& faces,Walker& walker){
        bool changed=escape.Sync(events,faces,solid.size()*2);
        for(auto& d:doors)if(events.Active(d.id)!=d.closed){
            d.closed=!d.closed;
            if(d.closed)actors[d.id].hp=float(events.entities[d.id].item);
            changed=true;
        }
        if(!changed)return;
        faces.resize(faces.size()-solid.size()*2);
        solid.clear();
        for(auto& d:doors)if(d.closed){
            solid.push_back(d.id);
            faces.push_back(d.lower);
            faces.push_back(d.upper);
        }
        walker.CollisionChanged(faces);
        for(auto i:people)if(actors[i].alive)actors[i].walker.CollisionChanged(faces);
    }
    bool DamageDoor(size_t face,size_t count,float damage){
        const size_t base=count-solid.size()*2;
        if(face<base||face>=count)return false;
        const auto id=solid[(face-base)/2];
        if(damage>0&&events.Active(id)){
            auto& body=actors[id];
            body.hp-=damage;
            if(events.entities[id].Rubble()){
                body.stride=0;
                body.motion=body.hp>0?1.f:4.f;
            }
            if(body.hp<=0){
                events.Remove(id);
                Report("Barricade destroyed");
            }
        }
        return true;
    }
    std::vector<unsigned> visible;
    float markerDelay=0,swing=0;
    std::vector<Throw> throws;
    Vec impact{};
    float impactTime=0,eyeHeight=170,notice=0;
    int use=-1;
    int operating=-1;
    float operationTime=0;
    float OperationProgress()const{
        if(operating<0)return 0;
        return std::min(1.f,operationTime*100/events.entities[operating].item);
    }
    bool impactHit=false;
    unsigned enemiesKilled=0;
    std::string status;
    void Init(){
        actors.resize(events.entities.size());
        for(unsigned i=0;i<events.entities.size();++i){
            const auto& e=events.entities[i];
            actors[i].origin=e.position;
            if(e.kind=="Character")people.push_back(i);
            if(e.kind=="FXFire")hazards.push_back(i);
            if(EscapeFlag(e,i)>=0)escapeProps.push_back(i);
            if(e.bits&12)buttons.push_back(i);
            if(e.kind=="TestWeapon"||e.kind=="DM_HealthPoint")pickups.push_back(i);
        }
    }
    void Reset(unsigned checkpoint){
        deaths.Reset();
        for(auto i:people){
            auto& a=actors[i];
            a.alive=a.spraying=false;events.entities[i].position=a.origin;
        }
        if(events.initialized)events.Reset(checkpoint);
        ai.ResetTrucks(actors);
        for(auto& d:doors){
            auto& body=actors[d.id];
            body.hp=float(events.entities[d.id].item);
            body.stride=body.motion=0;
        }
        player.Reset(events.may);eyeHeight=170;
        enemiesKilled=0;
        throws.clear();clouds.clear();impactTime=notice=0;use=-1;status.clear();
        operating=-1;operationTime=0;
        carried=-1;fires.clear();bursts.clear();
        if(nearFire)events.Cue(FireFar);
        nearFire=shieldRaised=walking=false;stepDistance=0;
        heat=flameClock=0;
        for(auto id:hazards)actors[id].water=0;
        for(auto id:escapeProps)actors[id].stride=0;
        visible.clear();markerDelay=swing=0;
    }
    void Report(const char* text){status=text;notice=1.8f;}
    Vec Target(unsigned i) const{
        const auto& e=events.entities[i];
        if(e.kind=="Character")return e.position+Vec{0,110,0};
        if(e.kind=="GenericButton"&&events.may)return e.position+Vec{0,100,0};
        // The 0-99 racks sit below their display props. Health anchors
        // can be at floor height. Buttons already have a target height.
        return e.kind=="TestWeapon"||e.kind=="DM_HealthPoint"?e.position+Vec{0,40,0}:e.position;
    }
    void Fall(unsigned i,Vec impulse,bool ragdoll){
        if(i>=deaths.binding.size()||deaths.binding[i]<0)return;
        auto& mesh=deaths.meshes[deaths.binding[i]];
        deaths.Spawn(i,events.entities[i].position,actors[i].yaw,impulse,ragdoll,Sample(i,mesh.pose));
    }
    static HitRegion HitPart(Vec relative,float yaw){
        // Invert the actor transform used by the renderer. The GCA rig's
        // left limbs are on +X. Approximate regions on the existing volumes.
        const float side=std::sin(yaw)*relative.z-std::cos(yaw)*relative.x;
        if(relative.y>=160)return QuickHit;
        if(relative.y<85&&std::abs(side)>3)return side>0?HitLeftLeg:HitRightLeg;
        if(relative.y>=90&&std::abs(side)>15)return side>0?HitLeftArm:HitRightArm;
        return HitChest;
    }
    void Hit(unsigned i,float damage,bool stun,Vec impulse={},HitRegion part=QuickHit){
        auto& a=actors[i];
        if(!a.alive||!events.Active(i))return;
        a.hit=.16f;
        // Group a single burst of pellets into one reaction. On May builds
        // the generic hit uses the chest action, as no quick clips exist.
        if((stun||(damage<a.hp&&(damage>0||part==HitLeftLeg||part==HitRightLeg)))&&
           !deaths.hitRates.empty()&&(!a.hitLane||a.hitTime>=.08f)){
            unsigned index=part;
            if(deaths.hitRates.size()==8&&(stun||part==QuickHit||(a.hitLane&&a.hitTime<.5f)))
                index=QuickHit+(i+a.hitLane)%3;
            a.hitLane=4+(index<deaths.hitRates.size()?index:unsigned(HitChest));
            a.hitTime=0;
        }
        if(stun){a.stun=3;return;}
        a.hp-=damage;
        if(a.hp<=0){
            if(events.entities[i].hostile)++enemiesKilled;
            const auto& role=events.entities[i].role;
            if(role=="BurnersBangerBehaviour")events.CueAt(ActorDeath,events.entities[i].position);
            if(role=="BurnersBruteBehaviour")events.CueAt(BruteDeath,events.entities[i].position);
            // May 2-01's noncombatants (fire crew and civilians) use clips.
            Fall(i,impulse,!events.may||events.entities[i].hostile);
            events.Remove(i);a.alive=false;
        }
    }
    // Intersect the finite cylinder and its two round caps. Work in local
    // centimetres and use nearest approach to avoid cancellation at distance.
    static bool RayCapsule(Vec from,Vec dir,Deaths::Segment segment,float radius,float& distance){
        const Vec edge=segment.b-segment.a;
        const float len=Length(edge);
        const float rr=radius*radius;
        const Vec origin=from-segment.a;
        const Vec axis=len>.0001f?edge*(1.f/len):Vec{};
        const float height=Dot(origin,axis);
        const Vec nearest=origin-axis*std::clamp(height,0.f,len);
        // hkCapsuleShape::castRay (May 0x273418) rejects a start inside
        // the shape. A passing escort can briefly overlap the camera.
        if(Dot(nearest,nearest)<rr)return false;
        const float prior=distance;
        auto entry=[&](Vec p,Vec v){
            const float speed=Dot(v,v);
            if(speed<1.e-12f)return prior;
            const float t=-Dot(p,v)/speed;
            const Vec d=p+v*t;
            const float gap=rr-Dot(d,d);
            return gap>=0?t-std::sqrt(gap/speed):prior;
        };
        auto accept=[&](float t){if(t>=0&&t<distance)distance=t;};
        accept(entry(origin,dir));
        if(len>.0001f){
            accept(entry(from-segment.b,dir));
            const float slope=Dot(dir,axis);
            const float t=entry(origin-axis*height,dir-axis*slope);
            const float h=height+slope*t;
            if(h>=0&&h<=len)accept(t);
        }
        return distance<prior;
    }
    // HUD and weapon use the same hit volumes. Skip the scene trace for
    // empty-space reticle queries. Only shots need the wall contact.
    int AimTarget(Vec from,Vec dir,const std::vector<Triangle>& faces,float* range=nullptr,
                  size_t* wall=nullptr,HitRegion* region=nullptr)const{
        const float limit=player.melee?180.f:player.weapon==Player::Taser?650.f:30000.f;
        float distance=limit;
        int target=-1;
        HitRegion part=HitChest;
        auto sphere=[&](unsigned i,Vec center,float radius){
            if(RayCapsule(from,dir,{center,center},radius,distance)){
                target=int(i);
                part=HitPart(from+dir*distance-events.entities[i].position,actors[i].yaw);
            }
        };
        for(auto i:people)if(actors[i].alive&&events.Active(i)&&int(i)!=carried){
            const auto pos=events.entities[i].position;
            const int slot=i<deaths.binding.size()?deaths.binding[i]:-1;
            if(slot<0||deaths.meshes[slot].capsules.empty()){
                // Legacy conversions do not carry animated collision keys.
                for(float y:{36.f,88.f,137.f,171.f})sphere(i,pos+Vec{0,y,0},y>160?18.f:30.f);
                continue;
            }
            const auto& mesh=deaths.meshes[slot];
            const auto sample=Sample(i,mesh.pose);
            const float c=-std::cos(actors[i].yaw),s=-std::sin(actors[i].yaw);
            auto local=[&](Vec v){return Vec{c*v.x-s*v.z,v.y,s*v.x+c*v.z};};
            const Vec eye=local(from-pos),ray=local(dir);
            for(const auto& cap:mesh.capsules)if(RayCapsule(eye,ray,cap.At(sample),cap.radius,distance)){
                target=int(i);
                switch(cap.region){
                case 9:part=HitHead;break;
                case 14:part=HitLeftLeg;break;
                case 15:part=HitRightLeg;break;
                case 16:part=HitLeftArm;break;
                case 17:part=HitRightArm;break;
                default:part=HitChest;break;
                }
            }
        }
        for(auto i:buttons)if(events.Hittable(i))sphere(i,Target(i),38);
        if(target<0&&!range&&!wall)return -1;
        const float surface=Trace(from,dir,limit,faces,wall);
        if(range)*range=std::min(surface,distance);
        if(region&&distance<surface)*region=part;
        return distance<surface?target:-1;
    }
    static float SpawnHealth(const std::string& role,bool may){
        // Character and behaviour health values use four PS2 units per point.
        if(role=="BurnersBangerBehaviour")return may?50:75;
        if(role=="BurnersBruteBehaviour"||role=="BurnersBlazerBehaviour")return 50;
        if(role=="SaintsProphetBehaviour")return 150;
        if(role=="Medic"||role=="MedicForPlayersTeam"||role=="CopForPlayersTeam")return 125;
        if(role=="SaintsAvengerBehaviour"||role=="Civilian"||role=="CivilianBehaviour"||
           role=="CivilianForPlayersTeam"||role=="Fireman"||role=="FiremanBehaviour"||
           role=="FiremanForPlayersTeam")return 75;
        return 100;
    }
    struct Contact {unsigned id;HitRegion part;Vec direction;float damage;};
    static unsigned Priority(HitRegion part){
        return part==HitHead?4:part==HitChest?3:part==HitLeftLeg||part==HitRightLeg?2:1;
    }
    void ApplyShot(Contact contact){
        auto [id,part,dir,damage]=contact;
        auto& actor=actors[id];
        const bool stun=player.weapon==Player::Taser;
        if(!stun&&!player.melee){
            // May 0x1e3da0..0x1e4094 counts shotgun head and leg pellets
            // separately. Its leg reaction sets absolute health to 100/4.
            const bool pellets=events.may&&player.weapon==Player::Shotgun;
            if(part==HitHead){
                if(!pellets||++actor.headPellets>=8){damage=actor.hp;actor.headPellets=0;}
            }else if(part==HitLeftLeg||part==HitRightLeg){
                if(events.may&&(!pellets||++actor.legPellets>=8)){
                    actor.legPellets=0;actor.hp=25;damage=0;
                }else damage*=.5f;
            }else if(part==HitLeftArm||part==HitRightArm)damage*=.5f;
        }
        Hit(id,damage,stun,dir*std::clamp(100.f+player.shot_damage*2.f,120.f,305.f),
            part==HitHead?QuickHit:part);
    }
    unsigned Shot(Vec from,Vec dir,const std::vector<Triangle>& faces,Surface* surface=nullptr,
                  std::vector<Contact>* batch=nullptr){
        size_t face;float distance;
        HitRegion part=HitChest;
        const int target=AimTarget(from,dir,faces,&distance,&face,&part);
        impact=from+dir*distance;impactHit=target>=0;impactTime=.13f;
        if(surface){
            *surface={255,dir*(-1)};
            if(target<0&&face<faces.size()){
                const auto& tri=faces[face];
                auto n=Direction(Cross(tri.b-tri.a,tri.c-tri.a));
                surface->normal=Dot(n,dir)>0?n*(-1):n;
                if(face<events.surfaces.size())surface->material=events.surfaces[face];
            }
        }
        if(target<0){
            if(player.weapon!=Player::Taser)impactHit=DamageDoor(face,faces.size(),player.shot_damage);
            return face<faces.size()?unsigned(HitWall):0u;
        }
        if(events.Hittable(target)){events.Operate(target);return HitWall;}
        Contact shot{unsigned(target),part,dir,player.shot_damage};
        if(batch){
            // October 0x1e5d60 accumulates pellet damage before 0x142c88
            // chooses one reaction and multiplier for the whole character.
            auto it=std::find_if(batch->begin(),batch->end(),[&](auto& h){return h.id==shot.id;});
            if(it==batch->end())batch->push_back(shot);
            else{
                it->damage+=shot.damage;
                if(Priority(part)>Priority(it->part))it->part=part;
            }
        }else ApplyShot(shot);
        return HitFlesh;
    }
    // Short-range pursuit, damage and blast responses are host approximations.
    // Only the original event scheduler may activate an actor or advance a wave.
    void Move(Walker& walker,float dt,float forward,float side,float sy,float cy,const std::vector<Triangle>& faces){
        if(!player.crouched&&!walker.CanStand())player.crouched=true;
        const float height=player.crouched?(std::abs(forward)>.1f?115.f:100.f):170.f;
        walker.height=height+6;
        eyeHeight+=(height-eyeHeight)*std::min(1.f,dt*14);
        if(lift.Riding())return;
        const float k=(player.shield?.3f:carried>=0?.7f:1.f)/std::max(1.f,std::hypot(forward,side));
        const float run=forward*events.forwardSpeed*k*(player.crouched?.5f:1.f);
        const float strafe=side*events.strafeSpeed*k*(player.crouched?(events.may?.5f:.3f):1.f);
        walker.Step(dt,run*sy+strafe*cy,run*cy-strafe*sy,false,faces);
    }
    void Step(float dt,Vec feet,Vec aim,bool interact,bool attack,const std::vector<Triangle>& faces){
        const float health=player.health;
        if(shieldRaised!=player.shield)events.Cue(player.shield?ShieldUp:ShieldDown);
        shieldRaised=player.shield;
        if(player.reloadSound==Player::ReloadSound::Cock)events.Cue(PistolCock);
        if(player.reloadSound==Player::ReloadSound::Load){
            switch(player.weapon){
            case Player::Pistol:events.Cue(PistolLoad);break;
            case Player::Rifle:events.Cue(RifleLoad);break;
            case Player::Shotgun:events.Cue(ShotgunLoad);break;
            case Player::MachinePistol:events.Cue(MachinePistolLoad);break;
            }
        }
        player.reloadSound=Player::ReloadSound::None;
        Vec travel=feet-previousFeet;
        if(walking&&!lift.Riding()&&Length(travel)<50){
            stepDistance+=std::hypot(travel.x,travel.z);
            const float stride=player.crouched?102.f:145.f;
            if(stepDistance>=stride){stepDistance-=stride;events.Cue(Footstep);}
        }else stepDistance=0;
        walking=true;previousFeet=feet;
        for(auto& b:bursts)b.age+=dt;
        std::erase_if(bursts,[](const Burst& b){return b.age>=b.lifetime;});
        notice=std::max(0.f,notice-dt);impactTime=std::max(0.f,impactTime-dt);
        const Vec eye=feet+Vec{0,eyeHeight,0};
        // The range rubble shakes on impact. Its destroyed clip stays at
        // the last key after the collision plane has been removed.
        for(auto& d:doors){
            auto& body=actors[d.id];
            if(!body.motion||!events.entities[d.id].Rubble())continue;
            const bool broken=events.Defeated(d.id);
            body.stride=std::min(3.f,body.stride+dt*3/(broken?1.4f:.4f));
            if(!broken&&body.stride==3)body.motion=0;
        }
        for(auto id:escapeProps){
            auto& prop=actors[id];
            prop.motion=4;
            const float duration=id==837?.167f:id==789?1.967f:2.f;
            prop.stride=events.Flag(EscapeFlag(events.entities[id],id))?
                std::min(3.f,prop.stride+dt*3/duration):0.f;
        }
        swing=std::max(0.f,swing-2*dt);
        if(carried>=0&&!events.Active(carried))carried=-1;
        auto assist=[&](unsigned i){
            return int(i)!=carried&&actors[i].alive&&!actors[i].escort&&events.Rescue(i);
        };
        markerDelay-=dt;
        if(markerDelay<=0){
            markerDelay=.2f;
            visible.clear();
            auto mark=[&](unsigned i){
                Vec ray=Target(i)-eye;
                float length=Length(ray);
                if(length<850&&Dot(ray,aim)>0&&Trace(eye,Direction(ray),length,faces)>=length)
                    visible.push_back(i);
            };
            for(auto i:pickups)if(events.Active(i))mark(i);
            for(auto i:people)if(assist(i))mark(i);
            for(auto i:buttons)if(events.Usable(i)||events.Hittable(i))mark(i);
        }
        use=-1;
        float closest=165;
        auto check=[&](unsigned i){
            const auto& entity=events.entities[i];
            const bool weapon=entity.kind=="TestWeapon";
            auto delta=Target(i)-eye;
            const float ray=Length(delta);
            const float dist=weapon?Length(entity.position-eye):ray;
            if(dist>=closest||Dot(aim,delta)<=ray*.48f)return;
            if(Trace(eye,Direction(delta),ray,faces)+(weapon?0.f:8.f)<ray)return;
            closest=dist;use=int(i);
        };
        for(auto i:buttons)if(events.Usable(i))check(i);
        for(auto i:pickups)if(events.Active(i))check(i);
        if(carried<0){
            for(auto i:people)if(assist(i))check(i);
        }else{
            use=-1;
            if(interact){
                // Set down on the same reachable floor as the player. Never
                // put a casualty through a wall or past an objective volume.
                auto& a=actors[carried];
                a.walker.Reset(feet,faces);
                a.brain={};
                events.entities[carried].position=a.walker.feet;
                carried=-1;Report("Set down");
            }
        }
        // One press starts an operation. Losing reach or line of sight
        // cancels it. Repeated input must not reset the progress bar.
        if(operating!=use)operating=-1;
        if(interact&&use>=0&&operating<0){
            const auto& e=events.entities[use];
            if(e.kind=="Character"){
                const unsigned mode=events.Rescue(use);
                if(mode&&events.RescueStart(use)){
                    actors[use].brain={};
                    if(mode==1){carried=use;Report("Carrying");}
                    else{actors[use].escort=true;Report("Following you");}
                    use=-1;
                }
            }else if(e.kind=="TestWeapon"){
                if(player.Equip(e.item))Report(WeaponName(e.item));
            }else if(e.kind=="DM_HealthPoint"&&player.health<100){
                player.health=100;events.Remove(use);use=-1;Report("Health restored");
            }else if(e.item&&(e.kind=="GenericButton"||e.kind=="ButtonProp")){
                operating=use;operationTime=0;
                events.BeginUse(use);
            }else if(events.Operate(use))Report("Activated");
        }
        if(operating>=0){
            operationTime+=dt;
            if(!events.Usable(operating))operating=-1;
            else if(operationTime+.00001f>=events.entities[operating].item*.01f){
                if(events.Operate(operating))Report("Activated");
                operating=use=-1;
            }
        }
        ai.StepTrucks(dt,events,actors);
        for(auto i:people){
            auto& e=events.entities[i];
            auto& a=actors[i];
            const auto* truck=ai.Ride(i);
            if(!events.Active(i)||(truck&&!actors[truck->id].alive)){a.alive=false;continue;}
            if(!a.alive){
                a.escort=false;a.brain={};
                a.action=a.hitLane=0;a.sinceAction=100;a.hitTime=0;
                a.headPellets=a.legPellets=0;
                a.hp=SpawnHealth(e.role,events.may);a.alive=true;a.stun=a.hit=a.stride=a.motion=0;a.attack=.7f;
                a.walker.Reset(a.origin,faces);
                a.yaw=std::atan2(e.forward.x,e.forward.z);
                e.position=a.walker.feet;
            }
            if(truck)e.position=truck->rider;
            a.sinceAction+=dt;
            a.hit=std::max(0.f,a.hit-dt);a.stun=std::max(0.f,a.stun-dt);
            if(a.hitLane){
                a.hitTime+=dt;
                if(a.hitLane-4>=deaths.hitRates.size()||a.hitTime*deaths.hitRates[a.hitLane-4]>=1)a.hitLane=0;
            }
            a.motion=std::max(0.f,a.motion-8*dt);
            if(i==Lift::passenger&&lift.Riding())continue;
            // A captive medic joins the team only after the rescue action.
            if(e.role=="MedicForPlayersTeam"&&!a.escort&&events.WaitingForRescue(i))continue;
            if(int(i)==carried)e.position=feet;
            else if(a.escort&&!ai.TeamOrders(i))ai.Follow(i,a,events,dt,feet,faces);
            else{
                ai.Step(i,a,events,player,dt,feet,eye,aim,faces);
                if(a.brain.action){
                    a.action=a.brain.action;a.sinceAction=0;a.hitLane=0;
                    if(a.action<=2&&Length(e.position-feet)<2000)
                        events.CueAt(a.action==2||e.role=="BurnersBangerBehaviour"?EnemyShotgun:EnemyPistol,e.position);
                }
                if(a.brain.retire){
                    Fall(i,{},false);
                    events.Remove(i);a.alive=false;continue;
                }
                if(a.brain.breach>=0)events.Remove(unsigned(a.brain.breach));
                if(a.brain.strike>=0)Hit(unsigned(a.brain.strike),7,false,
                    Direction(events.entities[a.brain.strike].position-e.position)*140);
                if((a.brain.barrel>=0||a.brain.barrel==-2)&&throws.size()<16){
                    const Vec start=e.position+Vec{0,155,0};
                    const Vec offset=(a.brain.barrel==-2?feet:events.entities[a.brain.barrel].position)-start;
                    // Original target solve (May 0x2245c4, October 0x121960).
                    // Release height and time to the landing pad are estimates.
                    const float time=std::clamp(Length(offset)/1100.f,1.2f,3.f);
                    throws.push_back({start,offset*(1.f/time)+Vec{0,Throw::Gravity(events.may)*.5f*time,0},
                                      20,32,Player::Molotov,true});
                }
            }
        }
        if(attack){
            if(player.melee||player.thrown)swing=1;
            if(player.thrown){
                float timer=player.weapon==Player::Molotov?20.f:player.grenadeFuse;
                if(throws.size()<16)throws.push_back({eye,Throw::Launch(aim),timer,player.shot_damage,player.weapon});
            }else{
                auto right=Direction(Cross({0,1,0},aim));
                auto up=Cross(aim,right);
                bool hit=false;
                unsigned sound=0;
                Vec contactPoint{};
                Surface surface;
                std::vector<Contact> batch;
                for(unsigned i=0;i<player.pellets;++i){
                    float a=float(i)*2.4f,r=.018f*std::sqrt(float(i));
                    Surface pellet;
                    unsigned contact=Shot(eye,Direction(aim+right*(std::cos(a)*r)+up*(std::sin(a)*r)),faces,&pellet,
                                          !events.may&&player.pellets>1?&batch:nullptr);
                    if(!sound||contact==HitFlesh){sound=contact;contactPoint=impact;surface=pellet;}
                    hit|=impactHit;
                }
                for(const auto& contact:batch)ApplyShot(contact);
                if(sound)events.CueAt(sound,contactPoint);
                if(sound==HitWall&&!player.melee)SurfaceImpact(contactPoint,surface);
                if(sound)impact=contactPoint;
                if(sound==HitFlesh&&player.weapon!=Player::Taser)BurstAt(contactPoint,Events::Blood);
                impactHit=hit;
            }
        }
        auto splash=[&](Vec at,float radius,float damage,bool stun){
            for(auto i:people)if(actors[i].alive){
                Vec ray=events.entities[i].position+Vec{0,98,0}-at;
                const float dist=Length(ray);
                if(dist<radius&&Trace(at,Direction(ray),dist,faces)>=dist)
                    Hit(i,damage*(1-dist/radius),stun,Direction(ray)*(450.f*(1-dist/radius)));
            }
        };
        for(auto& t:throws)if(t.Advance(dt,events.may,faces)){
            impact=t.pos;impactHit=false;impactTime=.35f;
            if(t.item==Player::Molotov){
                events.CueAt(MolotovBurst,t.pos);BurstAt(t.pos,Events::Flame);
                // October 0x121a5c and 0x231afc set different fire lifetimes.
                if(fires.size()<32)fires.push_back({t.pos,t.enemy?5.f:10.f});
                splash(t.pos,145,t.damage,false);
            }else if(t.item==Player::CS){
                BurstAt(t.pos,Events::Gas);
                if(clouds.size()<16)clouds.push_back({t.pos});
            }else{
                events.CueAt(GrenadeBurst,t.pos);
                BurstAt(t.pos,t.item==Player::PipeBomb?Events::Pipe:Events::Riot);
                // October 0x2068b8 and 0x206bb0. Both disable door damage.
                splash(t.pos,500,t.damage,t.item==Player::Riot);
            }
        }
        // October 0x20723c supplies the 500 cm, 31 second CS sphere.
        // Approximate continuing exposure with a once-per-second stun check.
        for(auto& c:clouds){
            if((c.pulse-=dt)<=0){splash(c.pos,500,0,true);c.pulse+=1;}
            c.life-=dt;
        }
        std::erase_if(clouds,[](const Gas& c){return c.life<=0;});
        FireStep(dt,feet,faces);
        deaths.Step(dt,eye,aim,faces,&events);
        if(player.health<health)events.Cue(PlayerHit);
        std::erase_if(throws,[](const Throw& t){return t.life<=0;});
    }
};
}
