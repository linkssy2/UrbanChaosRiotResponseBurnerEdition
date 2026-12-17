#pragma once
#include "xbe_roll_call_walk.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <istream>
#include <utility>
#include <vector>

namespace roll_call {
// The scene model supplies the static UVs and indices. Poses are frame-major
// signed short4 values in 1/16 cm, relative to base. Both frame and frame+1
// are valid whenever Step returns true. The camera never blends across cuts.
struct Cinematic {
    unsigned actor=UINT32_MAX,frame=0;
    float duration=0,blend=0,fov=0;
    float Seconds()const{return elapsed;}
    Vec base{},eye{},forward{},up{};
    bool active=false,ending=false;
    std::vector<int16_t> poses;

    bool Load(std::istream& in,unsigned vertexCount){
        *this=Cinematic{};
        if(!in)return false;
        auto first=in.tellg();
        in.seekg(0,std::ios::end);
        auto bytes=in.tellg()-first;
        if(first<0||bytes<8||bytes>128*1024*1024)return false;
        in.seekg(first);
        char magic[8];
        if(!in.read(magic,8))return false;
        if(!std::memcmp(magic,"RCCEND01",8)){
            uint32_t owners[2];
            if(bytes!=16||vertexCount||!in.read(reinterpret_cast<char*>(owners),8)||
               owners[0]>=4096||owners[1]>=4096||owners[0]==owners[1])return false;
            endCamera=owners[0];endTarget=owners[1];
            return true;
        }
        if(std::memcmp(magic,"RCCINE01",8)!=0)return false;
        if(bytes==8)return !vertexCount;
        Cinematic next;
        if(!next.Decode(in,bytes,vertexCount))return false;
        *this=std::move(next);
        Reset(0);
        return true;
    }

    void Reset(unsigned checkpoint){
        active=ending=false;
        done=keys.empty()||checkpoint!=0;
        elapsed=0;frame=0;blend=0;
        if(!done)Sample();
    }

    // May's mission-complete state (0x46a244..0x46a39c) holds the
    // player's view 0.5 + 4 seconds, then cuts between two 1-second fades.
    // This camera has no actor mesh and never blocks a restart or advances
    // an objective. The existing mission outcome is the only trigger.
    float Fade()const{
        return endCamera==UINT32_MAX?0.f:std::max(0.f,1.f-std::abs(elapsed-5.5f));
    }
    template<class EventState>
    bool Ending(float dt,EventState& events){
        if(endCamera==UINT32_MAX)return false;
        if(!events.may||events.outcome!=EventState::Outcome::Complete||
           endCamera>=events.entities.size()||endTarget>=events.entities.size()||
           events.entities[endCamera].kind!="EndOfLevelCamera"||
           events.entities[endTarget].kind!="GenericButton"||!events.Active(endCamera)){
            ending=false;elapsed=0;
            return false;
        }
        if(std::isfinite(dt)&&dt>0)elapsed=std::min(6.5f,elapsed+dt);
        if(elapsed<5.5f)return false;
        if(ending)return true;
        // 0x4e4b10 uses the authored +Z axis until the Look At target
        // exists. Neither the camera nor this target moves after victory.
        const auto& camera=events.entities[endCamera];
        eye=camera.position;
        Vec dir=camera.forward;
        if(events.Active(endTarget)){
            const auto& p=events.entities[endTarget].position;
            dir={p.x-eye.x,p.y-eye.y,p.z-eye.z};
        }
        if(!Valid(eye)||!Valid(dir)||dir.x*dir.x+dir.z*dir.z<.0001f)return false;
        forward=Unit(dir);
        up=Unit({-forward.x*forward.y,forward.x*forward.x+forward.z*forward.z,-forward.z*forward.y});
        ending=true;
        events.Cue(0x66b9a721u); // 0x46a344, NewsReader.amp#DramaticSurge
        return true;
    }

    template<class EventState>
    bool Step(float dt,EventState& events,bool skip=false){
        if(done||actor>=events.entities.size()||!events.Active(actor)||
           events.entities[actor].kind!="SimpleCutscene"){
            active=false;
            return false;
        }
        if(std::isfinite(dt)&&dt>0)elapsed+=dt;
        if(skip||elapsed>=duration){
            events.FinishCutscene(actor);
            done=true;active=false;
            return false;
        }
        Sample();
        active=true;
        return true;
    }

private:
    unsigned endCamera=UINT32_MAX,endTarget=UINT32_MAX;
    struct Key { float time;uint32_t camera;Vec eye,forward,up; };
    std::vector<Key> keys;
    bool done=true;
    float elapsed=0;
    static float Dot3(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
    static Vec Unit(Vec v){
        const float k=1/std::sqrt(Dot3(v,v));
        return {v.x*k,v.y*k,v.z*k};
    }
    static bool Valid(Vec p){
        return std::fabs(p.x)<=1e6f&&std::fabs(p.y)<=1e6f&&std::fabs(p.z)<=1e6f;
    }
    bool Decode(std::istream& in,std::streamoff bytes,unsigned nv){
        struct Header {uint32_t owner,count,vertices;float seconds,angle;Vec origin;};
        static_assert(sizeof(Header)==32&&sizeof(Key)==44);
        Header h{};
        if(!in.read(reinterpret_cast<char*>(&h),sizeof(h))||h.owner>=4096||
           !nv||nv>20000||h.vertices!=nv||h.count<2||h.count>1024||
           !(h.seconds>=.1f&&h.seconds<=50&&h.angle>=10&&h.angle<=150)||
           !Valid(h.origin)||bytes!=std::streamoff(40+h.count*(44+nv*6)))return false;
        actor=h.owner;base=h.origin;duration=h.seconds;fov=h.angle;
        keys.resize(h.count);
        poses.resize(size_t(h.count)*nv*4);
        std::vector<int16_t> xyz(nv*3);
        for(unsigned j=0;j<h.count;++j){
            Key& k=keys[j];
            if(!in.read(reinterpret_cast<char*>(&k),sizeof(k))||!(k.time>=0&&k.time<=1)||
               k.camera>=256||!Valid(k.eye)||!Valid(k.forward)||!Valid(k.up)||
               std::fabs(Dot3(k.forward,k.forward)-1)>.001f||
               std::fabs(Dot3(k.up,k.up)-1)>.001f||std::fabs(Dot3(k.up,k.forward))>.001f)return false;
            if(j){
                const auto& prev=keys[j-1];
                if(k.time<=prev.time)return false;
                if(k.camera==prev.camera&&(Dot3(k.forward,prev.forward)<.9f||Dot3(k.up,prev.up)<.9f))return false;
            }
            if(!in.read(reinterpret_cast<char*>(xyz.data()),nv*6))return false;
            auto* dst=poses.data()+size_t(j)*nv*4;
            for(unsigned i=0;i<nv;++i)std::copy_n(xyz.data()+3*i,3,dst+4*i);
        }
        return keys.front().time==0&&keys.back().time==1;
    }
    void Sample(){
        float time=elapsed/duration;
        while(frame+2<keys.size()&&time>=keys[frame+1].time)++frame;
        const auto& a=keys[frame];
        const auto& b=keys[frame+1];
        blend=std::clamp((time-a.time)/(b.time-a.time),0.f,1.f);
        float t=a.camera==b.camera?blend:0.f;
        auto mix=[t](Vec p,Vec q){
            return Vec{p.x+(q.x-p.x)*t,p.y+(q.y-p.y)*t,p.z+(q.z-p.z)*t};
        };
        eye=mix(a.eye,b.eye);
        forward=Unit(mix(a.forward,b.forward));
        Vec u=mix(a.up,b.up);
        float d=Dot3(u,forward);
        up=Unit({u.x-forward.x*d,u.y-forward.y*d,u.z-forward.z*d});
    }
};
}
