#pragma once
#include "xbe_roll_call_walk.h"
#include "xbe_roll_call_game.h"
#include "xbe_roll_call_cinematics.h"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <vector>

// The menu and renderer run on the presentation thread. Only the pad snapshot
// crosses from the input thread. No prototype state enters the campaign guest.
namespace roll_call {
enum class Kind { Mission, Arena, Test };
struct Entry { const char* label; const char* path; Kind kind=Kind::Mission; bool may=false; };
inline constexpr Entry Catalog[]={
    {"2-01","roll-call/may/2-01.rcmap",Kind::Mission,true},
    {"0-99","roll-call/october/0-99.rcmap",Kind::Test},
    {"1-01","roll-call/october/1-01.rcmap"},
    {"2-01","roll-call/october/2-01.rcmap"},
    {"3-01","roll-call/october/3-01.rcmap"},
    {"4-01","roll-call/october/4-01.rcmap"},
    {"12-01","roll-call/october/12-01.rcmap"},
    {"30-01","roll-call/october/30-01.rcmap",Kind::Arena},
    {"31-01","roll-call/october/31-01.rcmap",Kind::Arena},
    {"41-01","roll-call/october/41-01.rcmap",Kind::Arena},
    {"42-01","roll-call/october/42-01.rcmap",Kind::Arena}
};
inline bool Regular(const std::filesystem::path& path){
    std::error_code ec;
    for(auto part=path;!part.empty();part=part.parent_path()){
        auto s=std::filesystem::symlink_status(part,ec);
        if(ec||std::filesystem::is_symlink(s)||(part==path&&!std::filesystem::is_regular_file(s)))return false;
        if(part.has_root_path()&&part==part.root_path())break;
    }
    return true;
}
inline const std::vector<Entry>& Installed(){
    static const auto list=[](){
        std::vector<Entry> items;
        for(auto e:Catalog){
            std::filesystem::path path(e.path);
            if(Regular(path.parent_path()/"manifest.json")&&Regular(path))items.push_back(e);
        }
        return items;
    }();
    return list;
}

struct Vertex { Vec p; float u,v; uint32_t color; uint16_t rect[4]; };
struct Header { char magic[8]; uint32_t vertices,indices,faces,starts,width,height,boxes; };
struct Checkpoint { uint32_t index; Vec lo,hi; };
using Matrix=std::array<float,16>;
static_assert(sizeof(Vertex)==32&&sizeof(Header)==36&&sizeof(Triangle)==36&&sizeof(Checkpoint)==28);
struct Models {
    struct Range { uint32_t actor,first,count; };
    using Pose=ActorPose;
    static_assert(sizeof(Pose)==16);
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Range> ranges;
    std::vector<Pose> poses;
    std::vector<float> hitRates;
    std::vector<unsigned char> atlas;
    std::vector<int16_t> motion;
    struct WeaponClip { unsigned first=0; std::vector<float> times; };
    std::array<WeaponClip,3> weaponClips{}; // fire, reload or lower, May raise
    std::vector<Vec> muzzles;
    uint32_t projectile=0;
    Vec center{};
    bool Load(const std::filesystem::path& path,const Events* events=nullptr,bool scene=false){
        if(!Regular(path))return false;
        std::ifstream in(path,std::ios::binary|std::ios::ate);
        auto size=in.tellg();in.seekg(0);
        struct {char magic[8];uint32_t nv,ni,width,height;} header{};
        auto& [magic,nv,ni,w,h]=header;
        uint32_t nr=0;
        if(!in.read(reinterpret_cast<char*>(&header),24)||std::memcmp(magic,events?"RCACT001":"ROLLGUN1",8)||
           (events&&!in.read(reinterpret_cast<char*>(&nr),4)))return false;
        if(events&&!nr){
            if(size!=std::streamoff(28)||nv||ni||w||h)return false;
            *this=Models{};
            return true;
        }
        if(!nv||nv>300000||!ni||ni>nv*3||ni%3||nr>1024||w!=2048||!h||h>8192)return false;
        const auto bytes=std::streamoff((events?28:24)+nr*12+nv*32+ni*4+w*h*4);
        const auto walkEnd=bytes+8+24*nv;
        const auto poseEnd=walkEnd+12+16*nr+72*nv;
        const unsigned hits=events&&events->may?5u:8u;
        const bool reactions=events&&size==poseEnd+12+hits*(4+24*nv);
        const bool posed=events&&(size==poseEnd||reactions);
        const bool animated=events&&(size==walkEnd||posed);
        const bool reload=!events&&size==bytes+8+48*nv;
        const bool throwable=!events&&size==bytes+12;
        const bool firearm=!events&&!reload&&size>bytes+12&&size<=bytes+64*1024*1024;
        if(size!=bytes&&!animated&&!throwable&&!reload&&!firearm)return false;
        auto read=[&](auto& dst,size_t count){
            dst.resize(count);return !count||bool(in.read(reinterpret_cast<char*>(dst.data()),sizeof(dst[0])*count));
        };
        if(!read(ranges,nr)||!read(vertices,nv)||!read(indices,ni)||!read(atlas,w*h*4))return false;
        poses.clear();
        hitRates.clear();
        motion.clear();
        weaponClips={};
        muzzles.clear();
        if(firearm){
            char tag[8];uint32_t clips=0;
            if(!in.read(tag,8)||std::memcmp(tag,"RCGUNAN1",8)||
               !in.read(reinterpret_cast<char*>(&clips),4)||(clips!=2&&clips!=3))return false;
            const size_t words=size_t(std::streamoff(size)-bytes)/2;
            motion.reserve(words);
            for(unsigned i=0;i<clips;++i){
                auto& clip=weaponClips[i];
                uint32_t n=0;
                if(!in.read(reinterpret_cast<char*>(&n),4)||n<2||n>96||!read(clip.times,n)||
                   clip.times.front()!=0||!(clip.times.back()<=8))return false;
                for(unsigned j=1;j<n;++j)if(!(clip.times[j]>clip.times[j-1]))return false;
                if(!i){
                    if(!read(muzzles,n))return false;
                    for(auto p:muzzles)if(!(std::abs(p.x)<=1000&&std::abs(p.y)<=1000&&std::abs(p.z)<=1000))return false;
                }
                const size_t offset=motion.size(),count=size_t(n)*nv*4;
                if(offset+count>words)return false;
                clip.first=unsigned(offset/(nv*4));
                motion.resize(offset+count);
                if(!in.read(reinterpret_cast<char*>(motion.data()+offset),std::streamsize(count*2)))return false;
            }
            if(in.tellg()!=size)return false;
        }
        if(animated||reload){
            char tag[8];
            if(!in.read(tag,8)||std::memcmp(tag,reload?"RCLOAD01":"RCWALK01",8))return false;
            std::vector<int16_t> frames;
            // Legacy imports end after walk. RCPOSE01 adds idle, attack and
            // role-specific tracks, all relative to the same base vertices.
            // May reloads reuse the same four-key format for lower and raise.
            const unsigned lanes=reactions?4+hits:posed?4:reload?2:1;
            motion.resize(lanes*16*nv);
            for(unsigned lane=0;lane<lanes;++lane){
                if(posed&&lane==1){
                    uint32_t count=0;
                    if(!in.read(tag,8)||std::memcmp(tag,"RCPOSE01",8)||
                       !in.read(reinterpret_cast<char*>(&count),4)||count!=nr||!read(poses,nr))return false;
                }
                if(lane==4){
                    uint32_t count=0;
                    if(!in.read(tag,8)||std::memcmp(tag,"RCHIT001",8)||
                       !in.read(reinterpret_cast<char*>(&count),4)||count!=hits||!read(hitRates,hits))return false;
                    for(auto rate:hitRates)if(!(rate>=.1f&&rate<=10))return false;
                }
                if(!read(frames,12*nv))return false;
                for(unsigned i=0;i<nv;++i)for(unsigned j=0;j<4;++j)
                    std::copy_n(frames.data()+3*(nv*j+i),3,motion.data()+16*(lane*nv+i)+4*j);
            }
        }
        if(scene&&(nr!=1||animated))return false;
        for(unsigned i=0;i<nr;++i){
            const auto& r=ranges[i];
            if(r.actor>=events->entities.size()||r.first>=ni||!r.count||r.count>ni-r.first||r.count%3)return false;
            const auto& entity=events->entities[r.actor];
            if(posed){
                const auto& p=poses[i];
                if(!(p.idle>=0&&p.idle<=32&&p.attack>=0&&p.attack<=32&&p.loop>=0&&p.loop<=32)||
                   p.special>Pose::Vault||bool(p.special)!=(p.loop>0)||(p.idle>0)!=(entity.kind=="Character")||
                   (p.idle==0&&(p.attack>0||p.loop>0)))return false;
            }
            if(scene?entity.kind!="SimpleCutscene":entity.kind!="Character"&&!entity.Door()&&!entity.Elevator()&&!AI::IsTruck(entity)&&
               Game::EscapeFlag(entity,r.actor)<0)return false;
        }
        for(auto i:indices)if(i>=nv)return false;
        projectile=0;
        if(throwable){
            char tag[8];
            if(!in.read(tag,8)||std::memcmp(tag,"RCITEM01",8)||
               !in.read(reinterpret_cast<char*>(&projectile),4)||!projectile||projectile%3||projectile>=ni)return false;
            Vec lo=vertices[indices[0]].p,hi=lo;
            for(unsigned n=1;n<projectile;++n){
                Vec p=vertices[indices[n]].p;
                lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
            }
            if(Length(hi-lo)>80)return false;
            center=(lo+hi)*.5f;
        }
        for(auto& v:vertices)if(!(std::abs(v.p.x)<10000&&std::abs(v.p.y)<10000&&std::abs(v.p.z)<10000&&
           std::abs(v.u)<=8&&std::abs(v.v)<=8)||!v.rect[2]||!v.rect[3]||unsigned(v.rect[0]+v.rect[2])>w||
           unsigned(v.rect[1]+v.rect[3])>h)return false;
        return true;
    }
};
struct Map {
    Header h{};
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<Triangle> faces;
    std::vector<Matrix> starts;
    std::vector<Checkpoint> boxes;
    std::vector<unsigned char> atlas;
    Walker walker;
    Game game;
    Models people,pistol,shield,scene;
    Cinematic cine;
    float skipHold=0;
    bool waitRelease=false;
    std::array<Models,14> equipment;
    unsigned start=0;
    float yaw=0,pitch=0,notice=0;
    // The presenter supplies the PC player's settings. Intro cameras keep
    // their authored field of view.
    unsigned fov=53,weaponFov=100;
    bool sceneryLights=true,actorLights=true,distanceFog=true;
    // Only direct PLAYER -> RestartPoint boxes. No mission flags or saves.
    void SetCheckpoint(unsigned index){
        if(index<=start||index>=starts.size())return;
        start=index;
        const auto& m=starts[start];
        walker.SetRespawn({m[12],m[13],m[14]});
        notice=2.5f;
    }
    bool CheckRespawn(){
        const auto p=walker.feet;
        for(auto& box:boxes){
            if(box.index<=start||p.x<box.lo.x||p.x>box.hi.x||p.z<box.lo.z||p.z>box.hi.z||
               p.y+88<box.lo.y||p.y+88>box.hi.y)continue;
            SetCheckpoint(box.index);
            return true;
        }
        return false;
    }
    // The shaft only has a static basement floor. Keep the cabin support
    // ahead of the replaceable door triangles and block the empty landing.
    void LiftGeometry(float rise){
        const auto& lift=game.lift;
        auto& p=game.events.entities[lift.cab].position;
        p=game.actors[lift.cab].origin+Vec{0,rise,0};
        auto quad=[&](size_t face,Vec a,Vec u,Vec v){
            faces[face]={a,a+u,a+u+v};
            faces[face+1]={a,a+u+v,a+v};
        };
        // Bridge the 8 cm sill gap to the landing at local X -199.
        quad(lift.face,p+Vec{-201,15.2f,-217},{0,0,436},{397,0,0});
        auto origin=game.actors[lift.cab].origin;
        quad(lift.face+2,origin+Vec{-199,lift.time==0?1000.f:0.f,-178},{0,250,0},{0,0,356});
    }
    void LiftStep(float dt){
        auto& lift=game.lift;
        if(!lift.face||lift.time>=lift.duration||!(dt>0&&dt<=.1f))return;
        auto& events=game.events;
        auto& passenger=game.actors[lift.passenger];
        auto& cab=game.actors[lift.cab];
        if(lift.time==0){
            lift.called|=events.Flag(45);
            auto aboard=[&](Vec p){
                Vec d=p-cab.origin;
                return std::abs(d.x)<170&&std::abs(d.z)<194&&std::abs(d.y-15.2f)<5;
            };
            if(!lift.called||!passenger.escort||!aboard(walker.feet)||
               !aboard(passenger.walker.feet)||!events.OperateLift())return;
            passenger.brain={};
        }
        // Sampled vertical travel from the 4-01 ascent clip, in centimetres.
        static constexpr float travel[][2]={
            {1.9487f,0},{2.3519f,15.338f},{2.4862f,29.438f},{2.755f,69.608f},
            {3.091f,139.111f},{3.427f,225.585f},{3.763f,324.25f},{4.3677f,517.307f},
            {4.7037f,624.673f},{5.0397f,726.063f},{5.3757f,816.696f},{5.7116f,891.792f},
            {6.0476f,946.571f},{6.1148f,954.668f},{6.5852f,980.185f}};
        float t=lift.time=std::min(lift.duration,lift.time+dt);
        float rise=0;
        for(size_t i=1;i<std::size(travel);++i){
            auto a=travel[i-1],b=travel[i];
            rise=a[1]+(b[1]-a[1])*std::clamp((t-a[0])/(b[0]-a[0]),0.f,1.f);
            if(t<=b[0])break;
        }
        cab.motion=1;
        cab.stride=std::min({1.f,t/1.9487f,(lift.duration-t)/(lift.duration-6.5852f)});
        LiftGeometry(rise);
        walker.feet.y=passenger.walker.feet.y=faces[lift.face].a.y;
        events.entities[lift.passenger].position=passenger.walker.feet;
        if(!lift.Riding()){
            walker.CollisionChanged(faces);
            for(auto i:game.people)if(game.actors[i].alive)game.actors[i].walker.CollisionChanged(faces);
        }
    }
    void Spawn(unsigned index){
        notice=0;
        start=index%unsigned(starts.size());
        game.Reset(start);
        if(game.lift.face){
            game.lift.time=0;game.lift.called=false;
            game.actors[game.lift.cab].stride=0;
            LiftGeometry(0);
        }
        cine.Reset(start);
        cine.Step(0,game.events);
        skipHold=0;waitRelease=false;
        game.SyncDoors(faces,walker);
        const auto& m=starts[start];
        walker.Reset({m[12],m[13],m[14]},faces);
        yaw=std::atan2(m[8],m[10]);pitch=0;
    }
    bool Load(const char* path){
        if(!Regular(path))return false;
        std::ifstream in(path,std::ios::binary|std::ios::ate);
        auto size=in.tellg();in.seekg(0);
        if(!in.read(reinterpret_cast<char*>(&h),sizeof(h))||std::memcmp(h.magic,"ROLLMAP2",8)||h.boxes>128||
           !h.vertices||h.vertices>300000||!h.indices||h.indices%3||h.indices>3*h.vertices||
           !h.faces||h.faces>65536||!h.starts||h.starts>128||h.width!=2048||!h.height||h.height>8192)return false;
        const size_t bytes=sizeof(h)+h.vertices*sizeof(Vertex)+h.indices*4+h.faces*sizeof(Triangle)+
                           h.starts*sizeof(Matrix)+h.boxes*sizeof(Checkpoint)+h.width*h.height*4;
        if(size!=std::streamoff(bytes))return false;
        auto read=[&](auto& out,size_t count){
            out.resize(count);
            return bool(in.read(reinterpret_cast<char*>(out.data()),count*sizeof(out[0])));
        };
        if(!read(vertices,h.vertices)||!read(indices,h.indices)||!read(faces,h.faces)||
           !read(starts,h.starts)||(h.boxes&&!read(boxes,h.boxes))||!read(atlas,h.width*h.height*4))return false;
        if(!h.boxes)boxes.clear();
        auto valid=[](Vec p){return std::fabs(p.x)<=1e6f&&std::fabs(p.y)<=1e6f&&std::fabs(p.z)<=1e6f;};
        for(auto& v:vertices){
            auto r=v.rect;
            if(!valid(v.p)||!(std::fabs(v.u)<=8&&std::fabs(v.v)<=8)||!r[2]||!r[3]||
               unsigned(r[0]+r[2])>h.width||unsigned(r[1]+r[3])>h.height)return false;
        }
        for(auto i:indices)if(i>=vertices.size())return false;
        for(auto& f:faces)if(!valid(f.a)||!valid(f.b)||!valid(f.c))return false;
        for(auto& b:boxes)if(!b.index||b.index>=h.starts||!valid(b.lo)||!valid(b.hi)||
           b.lo.x>=b.hi.x||b.lo.y>=b.hi.y||b.lo.z>=b.hi.z)return false;
        for(auto& s:starts)for(auto value:s)if(!(std::fabs(value)<=1e6f))return false;
        Spawn(0);
        return true;
    }
    bool LoadGame(const Entry& entry){
        std::filesystem::path path(entry.path);
        const auto folder=path.parent_path();
        path.replace_extension(".rcevt");
        if(!Regular(path))return false;
        std::ifstream in(path,std::ios::binary);
        if(!game.events.Load(in,h.starts)||entry.may!=game.events.may||
           (!game.events.surfaces.empty()&&game.events.surfaces.size()!=h.faces)||
           !people.Load(path.replace_extension(".rcactors"),&game.events)||
           !scene.Load(path.replace_extension(".rcscene"),&game.events,true)||
           !pistol.Load(folder/"pistol.rcgun")||!shield.Load(folder/"shield.rcgun"))return false;
        for(const auto& fx:game.events.emitters)if(fx.data[29]+fx.data[31]>h.height)return false;
        if(!Regular(path.replace_extension(".rcdeath")))return false;
        std::ifstream deathData(path,std::ios::binary);
        if(!game.deaths.Load(deathData,people,game.events,h.height))return false;
        if(!Regular(path.replace_extension(".rcai")))return false;
        std::ifstream ai(path,std::ios::binary);
        if(!game.ai.Load(ai,game.events)||!Regular(path.replace_extension(".rccine")))return false;
        std::ifstream movie(path,std::ios::binary);
        if(!cine.Load(movie,unsigned(scene.vertices.size()))||
           (!scene.ranges.empty()&&cine.actor!=scene.ranges[0].actor))return false;
        for(unsigned i=2;i<equipment.size();++i){
            auto file=folder/(std::to_string(i)+".rcgun");
            if(Regular(file)&&!equipment[i].Load(file))return false;
        }
        game.Init();
        for(auto row:people.ranges)if(game.events.entities[row.actor].Elevator()){
            if(game.lift.face||row.actor!=game.lift.cab||game.events.entities.size()!=662||
               game.events.entities[game.lift.passenger].kind!="Character")return false;
            game.lift.face=faces.size();
            faces.resize(faces.size()+4);
        }
        // Measure each closed mesh along the authored basis, including
        // diagonal piles of debris. Shots and movement share the same plane.
        for(auto row:people.ranges)if(game.events.entities[row.actor].Door()){
            const auto& e=game.events.entities[row.actor];
            const auto& m=e.matrix;
            Vec right=Direction({m[0],0,m[2]}),front=Direction({m[8],0,m[10]});
            if(std::abs(Dot(right,front))>.01f)return false;
            Vec lo{10000,10000,10000},hi{-10000,-10000,-10000};
            for(unsigned n=row.first;n<row.first+row.count;++n){
                auto v=people.vertices[people.indices[n]].p;
                Vec p{Dot(v,right),v.y,Dot(v,front)};
                lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
            }
            Vec span=hi-lo;
            if(span.y<100||span.y>400||span.z>200||span.x<100||span.x>600)return false;
            const Vec base=e.position+front*((lo.z+hi.z)*.5f);
            const Vec a=base+right*lo.x+Vec{0,lo.y,0},c=base+right*hi.x+Vec{0,hi.y,0};
            Vec b{c.x,a.y,c.z},d{a.x,c.y,a.z};
            game.doors.push_back({row.actor,{a,b,c},{a,c,d}});
        }
        Spawn(0);
        return true;
    }
};
inline std::unique_ptr<Map> active;
inline std::atomic<uint64_t> sticks{};
inline std::atomic<unsigned> buttons{};
inline std::atomic<bool> playing{};
inline std::atomic<long> mouse_x{},mouse_y{};
inline uint64_t revision=0;
inline bool render_error=false;
inline bool Open(const Entry& entry){
    try{
        auto map=std::make_unique<Map>();
        if(!map->Load(entry.path)||!map->LoadGame(entry))return false;
        // The first arena start faces a brick wall. Use the open courtyard
        // start for exploration and keep all other authored starts selectable.
        if(std::strcmp(entry.path,"roll-call/october/41-01.rcmap")==0&&map->starts.size()==10)map->Spawn(5);
        active=std::move(map);++revision;render_error=false;
        return true;
    }catch(const std::exception&){return false;}
}
}
