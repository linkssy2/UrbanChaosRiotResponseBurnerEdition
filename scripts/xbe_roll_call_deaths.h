#pragma once
#include "xbe_roll_call_ai.h"
#include <array>
#include <cstring>
#include <istream>

namespace roll_call {
struct ActorPose {
    enum : uint32_t {None,Hose,Injured,Aim,Heal,Molotov,Vault};
    uint32_t special;
    float idle,attack,loop;
};
struct ActorSample { unsigned lane=0; float frame=0,weight=0; };

// Both thrown and released bottles reflect at walls and finish on level ground.
inline bool ItemContact(Vec& pos,Vec& velocity,float dt,const std::vector<Triangle>& faces,bool bottle,bool& resting){
    Vec direction=Direction(velocity);
    size_t face;
    float distance=Trace(pos,direction,Length(velocity)*dt,faces,&face);
    pos=pos+direction*distance;
    if(face==faces.size())return false;
    auto& f=faces[face];
    Vec normal=Direction(Cross(f.b-f.a,f.c-f.a));
    if(Dot(velocity,normal)>0)normal=normal*(-1);
    // May 0x2249b0, October 0x20c078.
    if(bottle&&std::abs(normal.x)<.05f&&std::abs(normal.z)<.05f)return true;
    // 0x205ea0, 0x20c1a0 and 0x224a20 reflect and retain 40%.
    velocity=(velocity-normal*(2*Dot(velocity,normal)))*.4f;
    resting=normal.y>.5f&&Length(velocity)<8;
    pos=pos+normal*(resting?5.f:.05f);
    if(resting)velocity={};
    return false;
}

// Visual bodies are separate from the mission's living actor list. No script,
// rescue or wave should wait for a body to settle or leave the camera.
struct Deaths {
    static constexpr unsigned maxBones=14, tips=5, slots=5;
    using Points=std::array<Vec,maxBones+tips>;
    struct Bone {int parent;float mass,radius,half;unsigned type;float limit;};
    struct Skin {uint8_t bone[4];float weight[3];};
    struct Clip {float duration;std::vector<int16_t> xyz;};
    static_assert(sizeof(Bone)==24&&sizeof(Skin)==16&&sizeof(Vec)==12);
    struct Basis {
        Vec x,y,z;
        Vec Map(Vec p)const{return x*p.x+y*p.y+z*p.z;}
        Vec Local(Vec p)const{return {Dot(p,x),Dot(p,y),Dot(p,z)};}
    };
    struct Socket { Basis axes;Vec pivot; };
    static_assert(sizeof(Socket)==48);
    struct Weapon {
        enum {Gun=1,Bat,Axe,Saw,Bottle};
        unsigned start,count,kind,first,vertices;
        std::vector<Socket> keys; // bind, RCPOSE and optional RCHIT lanes
    };
    struct Segment {Vec a,b;};
    struct Capsule {
        unsigned region;
        float radius;
        std::vector<Segment> keys;
        Segment At(ActorSample sample)const{
            const auto& base=keys.front();
            if(sample.lane>=(keys.size()-1)/4||sample.weight==0)return base;
            const unsigned frame=unsigned(sample.frame)&3;
            const float t=sample.frame-std::floor(sample.frame);
            const auto* lane=keys.data()+1+4*sample.lane;
            const auto& p=lane[frame];
            const auto& q=lane[(frame+1)&3];
            auto mix=[&](Vec bind,Vec x,Vec y){return bind+((x*(1-t)+y*t)-bind)*sample.weight;};
            return {mix(base.a,p.a,q.a),mix(base.b,p.b,q.b)};
        }
    };
    struct Mesh {
        unsigned first,count,start,indices,end;
        Points bind{};
        std::vector<Skin> skin;
        Clip clips[3];
        ActorPose pose{};
        std::vector<Weapon> weapons;
        std::vector<Capsule> capsules;
    };
    struct Drop {
        unsigned mesh,part,owner;
        Socket initial,current;
        Vec axis,velocity{};
        float age=0,distance=0,farTime=0;
        bool landed=false;
    };
    struct Body {
        unsigned actor,mesh,clip,serial;
        Vec origin;
        Basis facing;
        Points p{},previous{};
        float age=0,unused=5,remaining=0,still=0;
        bool physics=false,sleeping=false,grounded=false,placed=false;
        Vec anchor{},pool{},normal{};
        float spread=0,extent=0;
        size_t geometry=0;
        std::vector<Triangle> nearby;
    };
    std::vector<Bone> bones;
    std::vector<Mesh> meshes;
    std::vector<int> binding;
    std::vector<float> hitRates;
    std::vector<Body> bodies;
    std::vector<Drop> drops;
    unsigned poolRect[4]{},serial=0;
    bool may=false;

    // The two original hierarchies differ by two spine links. Extra end
    // points follow the head, left/right hand and left/right foot.
    unsigned Count()const{return unsigned(bones.size());}
    unsigned Head()const{return Count()-9;}
    unsigned Parent(unsigned j)const{
        if(j<Count())return unsigned(bones[j].parent);
        return Head()+2*(j-Count());
    }
    unsigned Child(unsigned i)const{
        if(i<Head()||(i-Head())%2)return i+1;
        return Count()+(i-Head())/2;
    }
    Basis Frame(const Points& p)const{
        const unsigned h=Head();
        Vec x=Direction((p[h+1]-p[h+3])+(p[h+5]-p[h+7]));
        Vec z=Direction(Cross(x,p[h-1]-p[0]));
        return {x,Cross(z,x),z};
    }
    template<class Model> bool Load(std::istream& in,const Model& model,const Events& events,unsigned height){
        *this=Deaths{};
        may=events.may;
        hitRates=model.hitRates;
        auto bytes=[&](auto* dst,size_t n){return bool(in.read(reinterpret_cast<char*>(dst),sizeof(*dst)*n));};
        char tag[8];unsigned counts[3];
        if(!bytes(tag,8)||std::memcmp(tag,"RCDEAD01",8)||!bytes(counts,3))return false;
        const auto [nb,nm,na]=counts;
        size_t actors=0;
        for(auto& r:model.ranges)actors+=events.entities[r.actor].kind=="Character";
        if(actors!=na||na>1024||nm>na)return false;
        if(!na)return !nb&&!nm&&in.peek()==EOF;
        if(nb!=(may?14u:12u)||!nm)return false;
        bones.resize(nb);
        if(!bytes(bones.data(),nb))return false;
        const unsigned h=Head();
        for(unsigned i=0;i<nb;++i){
            const auto& b=bones[i];
            int parent=i<=h||!((i-h)%2)?int(i)-1:i<h+5?int(h)-1:0;
            if(b.parent!=parent||b.type>2||(!i)!=(b.type==0)||
               !(b.mass>.01f&&b.mass<500&&b.radius>0&&b.radius<75&&b.half>0&&b.half<100&&
                 b.limit>=0&&b.limit<=3.142f))return false;
        }
        meshes.resize(nm);
        size_t budget=0;
        for(auto& m:meshes){
            unsigned info[4];
            if(!bytes(info,4)||!bytes(m.bind.data(),nb+tips))return false;
            m.first=info[0];m.count=info[1];m.start=info[2];m.indices=info[3];
            if(!m.count||!m.indices||m.indices%3||m.first>=model.vertices.size()||
               m.count>model.vertices.size()-m.first||m.start>=model.indices.size()||
               m.indices>model.indices.size()-m.start||(budget+=m.count)>model.vertices.size())return false;
            for(unsigned i=0;i<m.indices;++i)if(model.indices[m.start+i]-m.first>=m.count)return false;
            for(unsigned i=0;i<nb+tips;++i){
                if(!(Length(m.bind[i])<500))return false;
                if(i){
                    float len=Length(m.bind[i]-m.bind[Parent(i)]);
                    if(!(len>.05f&&len<150))return false;
                }
            }
            if(Length(Frame(m.bind).y)<.99f)return false;
            m.skin.resize(m.count);
            if(!bytes(m.skin.data(),m.count))return false;
            for(auto& v:m.skin){
                float sum=0;
                for(unsigned i=0;i<3;++i){
                    if(v.bone[i]>=nb||!(v.weight[i]>=0&&v.weight[i]<=1.001f))return false;
                    sum+=v.weight[i];
                }
                if(std::abs(sum-1)>.002f)return false;
            }
            for(auto& clip:m.clips){
                if(!bytes(&clip.duration,1)||!(clip.duration>=.1f&&clip.duration<=10))return false;
                clip.xyz.resize(m.count*24);
                if(!bytes(clip.xyz.data(),clip.xyz.size()))return false;
            }
        }
        binding.assign(events.entities.size(),-1);
        std::vector<bool> used(nm);
        for(unsigned i=0;i<na;++i){
            unsigned a[2];
            if(!bytes(a,2)||a[0]>=binding.size()||binding[a[0]]!=-1||a[1]>=nm||
               events.entities[a[0]].kind!="Character")return false;
            auto& m=meshes[a[1]];
            auto row=std::find_if(model.ranges.begin(),model.ranges.end(),[&](const auto& r){
                return r.actor==a[0]&&r.first==m.start&&r.count>=m.indices;
            });
            if(row==model.ranges.end()||model.poses.size()!=model.ranges.size())return false;
            if(used[a[1]]&&m.end!=row->first+row->count)return false;
            m.end=row->first+row->count;
            m.pose=model.poses[row-model.ranges.begin()];
            binding[a[0]]=int(a[1]);used[a[1]]=true;
        }
        unsigned parts;
        if(std::find(used.begin(),used.end(),false)!=used.end()||!bytes(poolRect,4)||
           poolRect[0]>1984||height<64||poolRect[1]>height-64||poolRect[2]!=64||poolRect[3]!=64||
           !bytes(tag,8)||std::memcmp(tag,"RCDROP01",8)||!bytes(&parts,1)||parts>nm*2)return false;
        for(unsigned i=0;i<parts;++i){
            unsigned span[3];
            if(!bytes(span,3))return false;
            const auto [start,count,kind]=span;
            auto it=std::find_if(meshes.begin(),meshes.end(),[&](const Mesh& m){
                return start==(m.weapons.empty()?m.start+m.indices:m.weapons.back().start+m.weapons.back().count);
            });
            if(it==meshes.end()||it->weapons.size()>=2||!count||count%3||start>=it->end||count>it->end-start||
               kind<Weapon::Gun||kind>Weapon::Bottle)return false;
            auto& w=it->weapons.emplace_back();
            w.start=start;w.count=count;w.kind=kind;
            auto a=model.indices.begin()+start;
            auto [lo,hi]=std::minmax_element(a,a+count);
            if(*lo<it->first+it->count||*hi-*lo>=8192)return false;
            w.first=*lo;w.vertices=*hi-*lo+1;
            w.keys.resize(17+4*hitRates.size());
            if(!bytes(w.keys.data(),w.keys.size()))return false;
            for(auto& k:w.keys){
                const auto& r=k.axes;
                if(!(Length(k.pivot)<1000&&std::abs(Length(r.x)-1)<.01f&&std::abs(Length(r.y)-1)<.01f&&
                     std::abs(Length(r.z)-1)<.01f&&std::abs(Dot(Cross(r.x,r.y),r.z)+1)<.01f))return false;
            }
        }
        // Layout 13 ends after the weapon sockets. New imports also carry
        // the ten damage shapes from each character's MDLHK file.
        if(in.peek()==EOF)return true;
        unsigned records;
        if(!bytes(tag,8)||std::memcmp(tag,"RCMDHK01",8)||!bytes(&records,1)||records!=nm)return false;
        for(auto& m:meshes){
            unsigned start,count;
            if(!bytes(&start,1)||start!=m.start||!bytes(&count,1)||count!=10)return false;
            unsigned remaining[19]{};
            remaining[9]=remaining[18]=1;
            for(unsigned i=14;i<=17;++i)remaining[i]=2;
            m.capsules.resize(count);
            for(auto& c:m.capsules){
                if(!bytes(&c.region,1)||c.region>18||!remaining[c.region]||
                   !bytes(&c.radius,1)||!(c.radius>0&&c.radius<=30))return false;
                --remaining[c.region];
                c.keys.resize(17+4*hitRates.size());
                if(!bytes(c.keys.data(),c.keys.size()))return false;
                for(const auto& s:c.keys)
                    if(!(Length(s.a)<500&&Length(s.b)<500&&Length(s.b-s.a)<150))return false;
            }
        }
        return in.peek()==EOF;
    }

    void Reset(){bodies.clear();drops.clear();serial=0;}
    void Release(const Body& b,ActorSample sample){
        const auto& m=meshes[b.mesh];
        const unsigned frame=unsigned(sample.frame)&3;
        const float t=sample.frame-std::floor(sample.frame);
        for(unsigned i=0;i<m.weapons.size();++i){
            const auto& w=m.weapons[i];
            // A bottle has already left the hand at the throw key. A
            // firefighter spraying the hose has put the axe away.
            if((w.kind==Weapon::Bottle&&sample.lane==2)||
               (w.kind==Weapon::Axe&&m.pose.special==ActorPose::Hose&&sample.lane==3))continue;
            if(w.keys.empty()||sample.lane>=(w.keys.size()-1)/4)continue;
            const auto& base=w.keys[0];
            auto keys=w.keys.data()+1+4*sample.lane;
            const auto& a=keys[frame];
            const auto& c=keys[(frame+1)&3];
            auto blend=[&](Vec bind,Vec p,Vec q){
                return b.facing.Map(bind+((p*(1-t)+q*t)-bind)*sample.weight);
            };
            // The renderer interpolates vertices. Restore rigid, left-handed
            // socket axes for the detached item, even between opposing keys.
            Vec x=blend(base.axes.x,a.axes.x,c.axes.x);
            Vec z=blend(base.axes.z,a.axes.z,c.axes.z);
            if(Length(x)<.01f||Length(Cross(x,z))<.01f){
                x=b.facing.Map(a.axes.x);z=b.facing.Map(a.axes.z);
            }
            x=Direction(x);
            Vec y=Direction(Cross(x,z));
            if(drops.size()>=32)drops.erase(drops.begin());
            auto& item=drops.emplace_back();
            item.mesh=b.mesh;item.part=i;item.owner=b.serial;item.axis=b.facing.x;
            item.initial=item.current={{x,y,Cross(y,x)},b.origin+blend(base.pivot,a.pivot,c.pivot)};
        }
    }
    void AdvanceDrops(float dt,Vec eye,const std::vector<Triangle>& faces,Events* events){
        std::erase_if(drops,[&](Drop& item){
            const auto& w=meshes[item.mesh].weapons[item.part];
            auto& pos=item.current.pivot;
            // A released, unlit bottle has zero launch velocity. On impact
            // October 20C0EC retires it without a burst or fire damage.
            if(w.kind==Weapon::Bottle){
                item.age+=dt;
                for(float left=dt;left>0;){
                    const float h=std::min(left,1.f/60);
                    left-=h;
                    item.velocity.y-=980*h;
                    bool stopped=false;
                    if(ItemContact(pos,item.velocity,h,faces,true,stopped)||stopped)return true;
                }
                return item.age>20;
            }
            if(may&&w.kind!=Weapon::Gun){
                if(std::none_of(bodies.begin(),bodies.end(),[&](auto& b){return b.serial==item.owner;}))return true;
            }else{
                item.farTime=Length(pos-eye)>2000?item.farTime+dt:0;
                if(item.farTime>5)return true;
            }
            if(item.landed)return false;
            // May Gun 207280 / Melee 239BC8 and October 20A99C / 28D350
            // sample support once and rotate around the owner's X axis.
            if(item.age==0)item.distance=Trace(pos,{0,-1,0},1000,faces);
            const float ground=item.initial.pivot.y-item.distance;
            auto& r=item.current.axes;
            if(item.distance<1000&&pos.y<=ground+35){
                // The equipment matrix swaps socket Y/Z. Melee flips the
                // last axis on landing (May 23A18C, October 28D76C).
                Vec flat{r.y.x,0,r.y.z};
                flat=Length(flat)>.001f?Direction(flat):Cross(item.axis,{0,1,0});
                r.x={0,r.x.y<0?1.f:-1.f,0};
                r.z=Cross(r.x,flat);
                r.y=w.kind==Weapon::Gun?flat:flat*(-1);
                pos.y=ground+9;
                item.landed=true;
                if(events){
                    if(w.kind==Weapon::Gun)events->CueAt(GunFloorRattle,pos);
                    if(w.kind==Weapon::Bat)events->CueAt(BatDrop,pos);
                }
                return false;
            }
            item.age+=dt;
            const float fall=700*item.age*item.age;
            if(item.distance==1000&&fall>=1000)return true;
            pos.y=item.initial.pivot.y-fall;
            if(item.distance<1000&&pos.y<ground+30)pos.y=ground+20;
            const float angle=.0089504067f*(item.initial.pivot.y-pos.y);
            const float c=std::cos(angle),s=std::sin(angle);
            auto turn=[&](Vec v){
                return v*c+Cross(item.axis,v)*s+item.axis*(Dot(item.axis,v)*(1-c));
            };
            const auto& base=item.initial.axes;
            r={turn(base.x),turn(base.y),turn(base.z)};
            return false;
        });
    }
    void Spawn(unsigned id,Vec origin,float yaw,Vec impulse,bool ragdoll=true,ActorSample sample={}){
        if(id>=binding.size()||binding[id]<0)return;
        // Bound the visual morgue independently of the five live physics slots.
        if(bodies.size()>=16){
            auto victim=std::min_element(bodies.begin(),bodies.end(),[](const Body& a,const Body& b){
                return a.unused<b.unused;
            });
            bodies.erase(victim);
        }
        Body& b=bodies.emplace_back();
        b.actor=id;b.mesh=unsigned(binding[id]);b.serial=serial++;b.clip=(id+b.serial)%3;
        const auto& m=meshes[b.mesh];
        b.origin=origin;
        const float c=-std::cos(yaw),s=-std::sin(yaw);
        b.facing={{c,0,-s},{0,1,0},{s,0,c}};
        Release(b,sample);
        b.physics=ragdoll&&std::count_if(bodies.begin(),bodies.end(),[](const Body& v){
            return v.physics&&!v.sleeping;
        })<int(slots);
        if(!b.physics)return;
        if(Length(impulse)<1)impulse=b.facing.z*110;
        impulse=impulse*std::min(1.f,550.f/Length(impulse));
        for(unsigned i=0;i<Count()+tips;++i){
            Vec at=m.bind[i];
            b.p[i]=origin+b.facing.Map(at);
            float scale=std::clamp((at.y-35)/95.f,.06f,1.35f);
            Vec kick=impulse*scale+b.facing.x*((id&1?1.f:-1.f)*scale*22);
            b.previous[i]=b.p[i]-kick*(1.f/120);
        }
    }
    // Candidate triangles use the active walk mesh, including opened doors.
    void Nearby(Body& b,const std::vector<Triangle>& faces)const{
        Vec at=b.physics?b.p[0]:b.origin;
        if(b.geometry==faces.size()&&Length(b.anchor-at)<100&&!b.nearby.empty())return;
        b.nearby.clear();b.anchor=at;b.geometry=faces.size();
        auto outside=[](float x,float a,float c,float d){
            return std::min({a,c,d})>x+310||std::max({a,c,d})<x-310;
        };
        for(auto& t:faces)if(!outside(at.x,t.a.x,t.b.x,t.c.x)&&!outside(at.z,t.a.z,t.b.z,t.c.z)&&
                             !outside(at.y,t.a.y,t.b.y,t.c.y))b.nearby.push_back(t);
    }
    static Vec Closest(Vec p,const Triangle& t){
        Vec ab=t.b-t.a,ac=t.c-t.a,ap=p-t.a;
        float d1=Dot(ab,ap),d2=Dot(ac,ap);
        if(d1<=0&&d2<=0)return t.a;
        Vec bp=p-t.b;
        float d3=Dot(ab,bp),d4=Dot(ac,bp);
        if(d3>=0&&d4<=d3)return t.b;
        float vc=d1*d4-d3*d2;
        if(vc<=0&&d1>=0&&d3<=0&&d1>d3)return t.a+ab*(d1/(d1-d3));
        Vec cp=p-t.c;
        float d5=Dot(ab,cp),d6=Dot(ac,cp);
        if(d6>=0&&d5<=d6)return t.c;
        float vb=d5*d2-d1*d6;
        if(vb<=0&&d2>=0&&d6<=0&&d2>d6)return t.a+ac*(d2/(d2-d6));
        float va=d3*d6-d5*d4;
        float u=d4-d3,v=d5-d6;
        if(va<=0&&u>=0&&v>=0&&u+v>0)return t.b+(t.c-t.b)*(u/(u+v));
        return t.a+(ab*vb+ac*vc)*(1.f/std::max(.00001f,va+vb+vc));
    }

    // Position constraints in centimetres. The original engine uses Havok.
    // Preserve the exported links and masses, approximating the hulls with
    // rounded joint contacts and the cone and hinge stops with angular limits.
    void Integrate(Body& b,const Mesh& m)const{
        auto& p=b.p;
        const unsigned n=Count()+tips,h=Head();
        float inv[maxBones+tips],radius[maxBones+tips];
        for(unsigned i=0;i<n;++i){
            const Bone& bone=bones[i<Count()?i:Parent(i)];
            inv[i]=1.f/bone.mass;
            radius[i]=i<Count()?bone.radius:std::min(6.f,bone.radius);
            if(i<=h)radius[i]=std::max(radius[i],std::min(12.f,bone.half));
            auto last=p[i];
            auto v=p[i]-b.previous[i];
            p[i]=last+v*std::min(.995f,8.f/std::max(.001f,Length(v)));
            p[i].y-=980.f/(120*120);
            b.previous[i]=last;
        }
        auto link=[&](unsigned i,unsigned j,float strength=1.f){
            auto ray=p[i]-p[j];
            float len=Length(ray);
            if(len<.0001f)return;
            auto correction=ray*((1-Length(m.bind[i]-m.bind[j])/len)*strength/(inv[i]+inv[j]));
            p[j]=p[j]+correction*inv[j];p[i]=p[i]-correction*inv[i];
        };
        const auto rest=Frame(m.bind);
        b.grounded=false;
        for(int pass=0;pass<6;++pass){
            for(unsigned i=1;i<n;++i)link(i,Parent(i));
            // Brace the rib cage and pelvis. Keep the two sides of the body
            // separated even after a side impact against a wall.
            link(0,h-1);link(h+1,h+3);link(h+5,h+7);
            for(unsigned arm:{h+1,h+3}){
                link(arm,h);link(arm,0);
                link(arm,h+5,.82f);link(arm,h+7,.82f);
                link(arm+4,1);
            }
            for(unsigned i=2;i<h;++i)link(0,i);
            auto axis=Frame(p);
            for(unsigned i=1;i<Count();++i){
                unsigned j=Child(i);
                Vec d=p[j]-p[i];
                float len=Length(d);
                if(len<.01f)continue;
                Vec target{};
                if(bones[i].type==2){
                    // Elbows bend forward, knees backward. The terminal links
                    // here end at the wrists/ankles, not the fingertips/toes.
                    Vec upper=Direction(p[i]-p[i-1]);
                    Vec bend=Direction(Cross(axis.x,upper))*(i<h+5?1.f:-1.f);
                    float a=std::atan2(Dot(d,bend),Dot(d,upper));
                    a=std::clamp(a,0.f,bones[i].limit);
                    target=upper*std::cos(a)+bend*std::sin(a);
                }else{
                    Vec pole=axis.Map(rest.Local(Direction(m.bind[j]-m.bind[i])));
                    if(i>h&&i<h+5)pole=Direction(axis.y*(-1)+axis.x*(i==h+1?.38f:-.38f));
                    float c=Dot(pole,d)/len;
                    if(c>=std::cos(bones[i].limit))continue;
                    Vec tangent=Direction(d-pole*(c*len));
                    target=pole*std::cos(bones[i].limit)+tangent*std::sin(bones[i].limit);
                }
                Vec delta=(target*len-d)*.38f;
                p[j]=p[j]+delta*.75f;p[i]=p[i]-delta*.25f;
            }
            if(pass!=2&&pass!=5)continue;
            for(auto& t:b.nearby){
                for(unsigned i=0;i<n;++i){
                    Vec diff=p[i]-Closest(p[i],t);
                    float sq=Dot(diff,diff),r=radius[i];
                    if(sq>r*r)continue;
                    Vec normal=sq>.0001f?Direction(diff):Direction(Cross(t.b-t.a,t.c-t.a));
                    Vec movement=p[i]-b.previous[i];
                    if(Dot(normal,diff-movement)<0)normal=normal*(-1);
                    p[i]=p[i]+normal*(r-Dot(diff,normal));
                    Vec slide=movement-normal*Dot(normal,movement);
                    b.previous[i]=p[i]-slide*.74f;
                    if(normal.y>.55f&&i<=h)b.grounded=true;
                }
            }
        }
        float largest=0;
        for(unsigned i=0;i<n;++i)largest=std::max(largest,Length(p[i]-b.previous[i]));
        b.still=b.grounded&&largest<.12f?b.still+1.f/120:0;
        if(b.still>.3f||(b.grounded&&b.age>4))b.sleeping=true;
    }

    static Vec ClipPoint(const Mesh& m,const Body& b,unsigned k){
        const auto& clip=m.clips[b.clip];
        float frame=std::min(7.f,b.age*7/clip.duration);
        unsigned a=std::min(6u,unsigned(frame));
        auto sample=[&](unsigned f){
            auto q=clip.xyz.data()+3*(f*m.count+k);
            return Vec{float(q[0]),float(q[1]),float(q[2])};
        };
        return b.origin+b.facing.Map((sample(a)*(1-(frame-a))+sample(a+1)*(frame-a))*(1.f/64));
    }
    void PlacePool(Body& b,const Mesh& m)const{
        b.placed=true;
        Vec at=b.p[Head()-1];
        if(!b.physics){
            at={};
            unsigned n=0;
            for(unsigned k=0;k<m.count;++k)if(m.skin[k].bone[0]==Head()-1){
                at=at+(ClipPoint(m,b,k)-b.origin);++n;
            }
            at=b.origin+at*(1.f/std::max(1u,n));
        }
        Vec from=at+Vec{0,25,0};
        size_t face;
        float d=Trace(from,{0,-1,0},70,b.nearby,&face);
        if(face==b.nearby.size())return;
        auto& t=b.nearby[face];
        Vec normal=Direction(Cross(t.b-t.a,t.c-t.a));
        if(std::abs(normal.y)<.8f)return;
        b.normal=normal.y>0?normal:normal*(-1);
        b.pool=from-Vec{0,d,0};
        Vec u=Direction(Cross(b.normal,b.facing.z)),v=Cross(u,b.normal);
        // Shrink or reject the decal at steps, holes or ledges. Keep the
        // original surface orientation so the expanding edge stays grounded.
        for(float size:{72.f,48.f,30.f}){
            bool supported=true;
            for(float x:{-1.f,0.f,1.f})for(float z:{-1.f,0.f,1.f}){
                Vec test=b.pool+(u*x+v*z)*size+b.normal*12;
                if(std::abs(Trace(test,b.normal*(-1),24,b.nearby)-12)>1.f)supported=false;
            }
            if(supported){b.extent=size;b.spread=.01f;break;}
        }
    }
    void Step(float dt,Vec eye,Vec aim,const std::vector<Triangle>& faces,Events* events=nullptr){
        if((bodies.empty()&&drops.empty())||!(dt>0))return;
        dt=std::min(.1f,dt);
        std::erase_if(bodies,[&](Body& b){
            auto& m=meshes[b.mesh];
            b.age+=dt;
            auto ray=(b.physics?b.p[0]:b.origin)-eye;
            if(!std::isfinite(Dot(ray,ray))||ray.y<-25000)return true;
            // May polls visibility at five second intervals. October requires
            // a continuous interval off-camera. Err on the side of keeping
            // bodies near a viewport edge or underneath the player.
            bool seen=Dot(ray,aim)>Length(ray)*.52f-185.f;
            if(!may&&seen)b.unused=5;
            else if((b.unused-=dt)<=0){
                if(!seen)return true;
                b.unused=5;
            }
            if(b.physics&&!b.sleeping){
                Nearby(b,faces);
                b.remaining+=dt;
                while(b.remaining>=1.f/120&&!b.sleeping){
                    Integrate(b,m);b.remaining-=1.f/120;
                }
            }
            if(!b.placed&&(b.physics?b.sleeping:b.age>=m.clips[b.clip].duration)){
                Nearby(b,faces);
                PlacePool(b,m);
                b.nearby.clear();
            }
            if(b.spread>0)b.spread=std::min(1.f,b.spread+dt*.4f);
            return false;
        });
        AdvanceDrops(dt,eye,faces,events);
    }
    // Transform skinned vertices from the original idle skeleton. Follow
    // the torso twist first and then align each individual limb segment.
    template<class Vertex>void SkinBody(const Body& b,const Vertex* source,Vertex* out)const{
        auto& m=meshes[b.mesh];
        Basis transforms[maxBones];
        if(b.physics){
            const auto bind=Frame(m.bind),live=Frame(b.p);
            for(unsigned i=0;i<Count();++i){
                unsigned j=Child(i);
                Vec u=live.Map(bind.Local(Direction(m.bind[j]-m.bind[i])));
                Vec v=Direction(b.p[j]-b.p[i]);
                Vec axis=Cross(u,v);
                float cosine=Dot(u,v);
                auto align=[&](Vec a){
                    Vec r=live.Map(bind.Local(a));
                    if(cosine<-.9999f){
                        Vec q=Direction(Cross(u,std::abs(Dot(live.x,u))<.9f?live.x:live.y));
                        return q*(2*Dot(q,r))-r;
                    }
                    return r+Cross(axis,r)+Cross(axis,Cross(axis,r))*(1/(1+cosine));
                };
                transforms[i]={align({1,0,0}),align({0,1,0}),align({0,0,1})};
            }
        }
        for(unsigned k=0;k<m.count;++k){
            auto& v=out[k];v=source[m.first+k];
            if(!b.physics){v.p=ClipPoint(m,b,k);continue;}
            auto& skin=m.skin[k];
            Vec sum{};
            for(unsigned j=0;j<3&&skin.weight[j]>0;++j){
                unsigned i=skin.bone[j];
                sum=sum+(b.p[i]+transforms[i].Map(v.p-m.bind[i]))*skin.weight[j];
            }
            v.p=sum;
        }
    }
};
}
