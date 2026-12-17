#pragma once
#include "xbe_roll_call.h"
#include <d3d12.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

// Draw the imported level on the port's swap chain. No guest render targets,
// depth buffers, descriptors or shaders are used by the exploration mode.
namespace roll_call {
using Microsoft::WRL::ComPtr;
struct Gpu {
    ComPtr<ID3D12Resource> vertex,index,atlas,depth;
    ComPtr<ID3D12DescriptorHeap> dsv;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pso[5];
    ComPtr<ID3D12PipelineState> particles,sprites[3];
    ComPtr<ID3D12Resource> thermalScene;
    ComPtr<ID3D12DescriptorHeap> thermalRtv,thermalSrv;
    ComPtr<ID3D12PipelineState> palette;
    unsigned count[5]{},firstIndex[5]{},sceneCount[4]{};
    ID3D12Device* owner=nullptr;
    uint64_t version=0;
    unsigned w=0,h=0;
    ComPtr<ID3D12Resource> zeroPose,cinematic;
    void BindPose(ID3D12GraphicsCommandList* list,ID3D12Resource* motion=nullptr,UINT laneBytes=0,UINT lane=0)const{
        D3D12_VERTEX_BUFFER_VIEW zero{zeroPose->GetGPUVirtualAddress(),32,0};
        D3D12_VERTEX_BUFFER_VIEW views[]{zero,zero,zero};
        if(laneBytes)views[0]={motion->GetGPUVirtualAddress()+lane*laneBytes,laneBytes,32};
        list->IASetVertexBuffers(1,3,views);
    }
    struct ModelBuffers {
        ComPtr<ID3D12Resource> vertex,index,atlas,motion;
        void Bind(ID3D12GraphicsCommandList* list,const Models& mesh)const{
            D3D12_VERTEX_BUFFER_VIEW vb{vertex->GetGPUVirtualAddress(),UINT(mesh.vertices.size()*sizeof(Vertex)),sizeof(Vertex)};
            D3D12_INDEX_BUFFER_VIEW ib{index->GetGPUVirtualAddress(),UINT(mesh.indices.size()*4),DXGI_FORMAT_R32_UINT};
            list->IASetVertexBuffers(0,1,&vb);list->IASetIndexBuffer(&ib);
            list->SetGraphicsRootShaderResourceView(1,atlas->GetGPUVirtualAddress());
        }
    } actors,pistol,shield,scene,equipment[14];
    bool Prepare(ModelBuffers& b,const Models& model){
        return model.indices.empty()||((model.motion.empty()||Upload(b.motion,model.motion.data(),model.motion.size()*2))&&
            Upload(b.vertex,model.vertices.data(),model.vertices.size()*sizeof(Vertex))&&
            Upload(b.index,model.indices.data(),model.indices.size()*4)&&Upload(b.atlas,model.atlas.data(),model.atlas.size()));
    }
    bool Upload(ComPtr<ID3D12Resource>& out,const void* data,size_t size){
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;desc.Width=size;desc.Height=1;
        desc.DepthOrArraySize=desc.MipLevels=1;desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        D3D12_HEAP_PROPERTIES props{D3D12_HEAP_TYPE_UPLOAD};
        if(FAILED(owner->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&desc,
                D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(&out))))return false;
        void* mapped=nullptr;D3D12_RANGE none{};
        if(FAILED(out->Map(0,&none,&mapped)))return false;
        std::memcpy(mapped,data,size);out->Unmap(0,nullptr);
        return true;
    }
    // A frame keeps its own upload alive through the backend's fence. Only
    // reuse a buffer after every command list referencing it has retired.
    struct Stream { ComPtr<ID3D12Resource> buffer; };
    struct Submission { std::shared_ptr<Gpu> gpu;std::shared_ptr<Stream> stream; };
    std::vector<std::shared_ptr<Stream>> streams;
    std::vector<Vertex> posed;
    bool DrawBodies(ID3D12GraphicsCommandList* list,const Map& map,const float* cam,std::shared_ptr<Gpu>& frame,bool thermal){
        const auto& d=map.game.deaths;
        if(d.bodies.empty()&&d.drops.empty())return true;
        struct Batch {unsigned start,count;int base;};
        std::vector<Batch> draws;
        posed.clear();
        for(auto& b:d.bodies){
            auto& m=d.meshes[b.mesh];
            size_t first=posed.size();
            draws.push_back({m.start,m.indices,int(first)-int(m.first)});
            posed.resize(first+m.count);
            d.SkinBody(b,map.people.vertices.data(),posed.data()+first);
        }
        for(auto& item:d.drops){
            const auto& w=d.meshes[item.mesh].weapons[item.part];
            const auto& bind=w.keys[0];
            draws.push_back({w.start,w.count,int(posed.size())-int(w.first)});
            for(unsigned k=0;k<w.vertices;++k){
                auto v=map.people.vertices[w.first+k];
                v.p=item.current.pivot+item.current.axes.Map(bind.axes.Local(v.p-bind.pivot));
                posed.push_back(v);
            }
        }
        unsigned firstPool=unsigned(posed.size());
        for(auto& b:d.bodies)if(b.spread>0){
            Vec across=Direction(Cross(b.normal,b.facing.z));
            Vec along=Cross(across,b.normal);
            float size=b.spread*(2-b.spread)*b.extent;
            // Use the map's original expanding splat on the support plane.
            for(unsigned i:{0,1,2,2,1,3}){
                float x=(i&1)?1.f:-1.f,z=(i&2)?1.f:-1.f;
                Vertex v{};
                v.p=b.pool+b.normal*.75f+(across*x+along*z)*size;
                v.u=.5f+x*.4999f;v.v=.5f+z*.4999f;
                v.color=0x827f7f7f;
                for(int k=0;k<4;++k)v.rect[k]=uint16_t(d.poolRect[k]);
                posed.push_back(v);
            }
        }
        auto free=std::find_if(streams.begin(),streams.end(),[](auto& s){return s.use_count()==1;});
        if(free==streams.end()){
            streams.push_back(std::make_shared<Stream>());
            free=streams.end()-1;
        }
        auto& buffer=(*free)->buffer;
        const UINT bytes=UINT(posed.size()*sizeof(Vertex));
        if(!buffer||buffer->GetDesc().Width<bytes){
            if(!Upload(buffer,posed.data(),bytes))return false;
        }else{
            void* data=nullptr;D3D12_RANGE none{};
            if(FAILED(buffer->Map(0,&none,&data)))return false;
            std::memcpy(data,posed.data(),bytes);
            buffer->Unmap(0,nullptr);
        }
        auto keep=std::make_shared<Submission>(Submission{frame,*free});
        frame=std::shared_ptr<Gpu>(keep,this);
        BindPose(list);
        actors.Bind(list,map.people);
        D3D12_VERTEX_BUFFER_VIEW vb{buffer->GetGPUVirtualAddress(),bytes,sizeof(Vertex)};
        list->IASetVertexBuffers(0,1,&vb);
        list->SetGraphicsRoot32BitConstants(0,16,cam,0);
        for(size_t i=0;i<draws.size();++i){
            const auto& draw=draws[i];
            if(thermal){
                const float heat=i<d.bodies.size()?.8f:0.f;
                list->SetGraphicsRoot32BitConstants(3,1,&heat,7);
            }
            list->DrawIndexedInstanced(draw.count,1,draw.start,draw.base,0);
        }
        if(thermal){
            const float world=-1;
            list->SetGraphicsRoot32BitConstants(3,1,&world,7);
        }
        if(firstPool<posed.size()){
            list->SetGraphicsRootShaderResourceView(1,atlas->GetGPUVirtualAddress());
            list->SetPipelineState(pso[3].Get());
            list->DrawInstanced(UINT(posed.size()-firstPool),1,firstPool,0);
            list->SetPipelineState(pso[0].Get());
        }
        return true;
    }
    // Only allocate the extra scene target when goggles are actually used.
    bool PrepareThermal(){
        if(thermalSrv)return true;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width=w;desc.Height=h;desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        D3D12_HEAP_PROPERTIES props{D3D12_HEAP_TYPE_DEFAULT};
        D3D12_DESCRIPTOR_HEAP_DESC rtv{D3D12_DESCRIPTOR_HEAP_TYPE_RTV,1,D3D12_DESCRIPTOR_HEAP_FLAG_NONE,0};
        D3D12_DESCRIPTOR_HEAP_DESC srv{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,1,D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE,0};
        if(FAILED(owner->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_RENDER_TARGET,
                nullptr,IID_PPV_ARGS(&thermalScene)))||
           FAILED(owner->CreateDescriptorHeap(&rtv,IID_PPV_ARGS(&thermalRtv)))||
           FAILED(owner->CreateDescriptorHeap(&srv,IID_PPV_ARGS(&thermalSrv))))return false;
        owner->CreateRenderTargetView(thermalScene.Get(),nullptr,thermalRtv->GetCPUDescriptorHandleForHeapStart());
        owner->CreateShaderResourceView(thermalScene.Get(),nullptr,thermalSrv->GetCPUDescriptorHandleForHeapStart());
        return true;
    }
    void ApplyPalette(ID3D12GraphicsCommandList* list,D3D12_CPU_DESCRIPTOR_HANDLE output)const{
        list->OMSetRenderTargets(1,&output,FALSE,nullptr);
        D3D12_RESOURCE_BARRIER b{};
        b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition={thermalScene.Get(),0,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE};
        list->ResourceBarrier(1,&b);
        ID3D12DescriptorHeap* heap=thermalSrv.Get();
        list->SetDescriptorHeaps(1,&heap);
        list->SetGraphicsRootDescriptorTable(4,heap->GetGPUDescriptorHandleForHeapStart());
        list->SetPipelineState(palette.Get());
        list->DrawInstanced(3,1,0,0);
        std::swap(b.Transition.StateBefore,b.Transition.StateAfter);
        list->ResourceBarrier(1,&b);
    }
    bool Init(ID3D12Device* dev,unsigned width,unsigned height,const Map& map){
        owner=dev;version=revision;w=width;h=height;
        static constexpr char src[]=R"(
cbuffer Camera : register(b0) { float4 eye; float4 rightAxis; float4 upAxis; float4 look; };
cbuffer Emitter : register(b1) {
    float4 extentLife,forceAngle,gravityDrag,firstColor,lastColor,diameterSpin,schedule,atlasRect;
};
cbuffer Atmosphere : register(b2) { float4 haze; float4 limits; };
ByteAddressBuffer pixels : register(t0);
// World draws reuse the emitter constants as four camera-space point lights.
float3 incident(float3 v,float4 center,float4 tint){
    float f=saturate((center.w-length(center.xyz-v))*tint.w);
    return tint.rgb*(f*f*(3-2*f));
}
struct Out { float4 pos:SV_Position; float2 uv:TEXCOORD0; float3 color:COLOR;
             nointerpolation uint4 rect:TEXCOORD1; float distance:TEXCOORD2;
             nointerpolation float overlay:TEXCOORD3; };
Out VS(float3 p:POSITION,float2 uv:TEXCOORD0,float4 tint:COLOR,uint4 rect:TEXCOORD1,
       int4 a:TEXCOORD2,int4 b:TEXCOORD3,int4 c:TEXCOORD4,int4 d:TEXCOORD5,
       int4 current:TEXCOORD6,int4 nextFrame:TEXCOORD7) {
    Out o;
    if(look.w<0){
        p=lerp(float3(current.xyz),float3(nextFrame.xyz),upAxis.w)/16.0;
    }else if(look.w>0){
        float3 poses[4]={a.xyz,b.xyz,c.xyz,d.xyz};
        uint frame=(uint)upAxis.w&3u;
        p+=lerp(poses[frame],poses[(frame+1u)&3u],frac(upAxis.w))*(look.w/64.0);
    }
    uint tag=(uint)round(tint.a*255.0);
    bool sky=tag==0;
    o.overlay=tag==131 ? 2.0 : tag==130 ? -1.0 : tag>0 && tag<=129 ? min(tag,128u)/128.0 : 0.0;
    float3 v=sky?p.xzy*600:p-eye.xyz;
    float z=dot(v,look.xyz);
    o.pos=float4(dot(v,rightAxis.xyz),dot(v,upAxis.xyz),z-3.0,z);
    o.uv=uv;o.color=sky?float3(0.5,0.5,0.5):tint.rgb;o.rect=rect;o.distance=sky?0:z;
    // Only the October taser supplies a negative rightAxis.w. Both LCDs
    // follow their animated geometry and use the existing atlas sampler.
    if(rightAxis.w<0){
        if(rect.z==32&&rect.w==192){
            o.rect.y+=32*(uint)clamp(-rightAxis.w-1,0,5);
            o.rect.w=32;
        }else if(rect.z==64&&rect.w==320){
            o.rect.y+=16*(uint)clamp(eye.w,0,19);
            o.rect.w=16;
        }
    }
    if(!sky && o.overlay<=0){
        float3 view=float3(dot(v,normalize(rightAxis.xyz)),dot(v,normalize(upAxis.xyz)),z);
        float3 light=incident(view,extentLife,forceAngle)+incident(view,gravityDrag,firstColor)
                    +incident(view,lastColor,diameterSpin)+incident(view,schedule,atlasRect);
        o.color+=light*(.12+.45*o.color)*(limits.z>0?.06:1);
    }
    return o;
}
float4 texel(uint2 p) {
    uint rgba=pixels.Load((p.y*2048+p.x)*4);
    return float4(rgba&255,(rgba>>8)&255,(rgba>>16)&255,rgba>>24)/255.0;
}
float4 sampleRect(float2 coord,uint4 rect) {
    float2 uv=coord*(rect.zw-1);
    uint2 a=(uint2)uv+rect.xy;
    uint2 b=min(a+1,rect.xy+rect.zw-1);
    float2 f=frac(uv);
    return lerp(lerp(texel(a),texel(uint2(b.x,a.y)),f.x),
                lerp(texel(uint2(a.x,b.y)),texel(b),f.x),f.y);
}
float4 PS(Out i):SV_Target {
    float4 t=sampleRect(i.overlay==2.0?saturate(i.uv):frac(i.uv),i.rect);
    // GS MODULATE uses 128 as unity. Zeroes in a projected light or
    // shadow must contribute nothing, even beside another light.
    float3 lit=saturate(t.rgb*i.color*(255.0/128.0));
    if(limits.z>0){
        // GS HIGHLIGHT2 for model instances. Keep the texture alpha and
        // add the authored temperature to the modulated green channel.
        if(limits.w>=0){
            float intensity=floor(255*.15*(1+limits.w));
            lit.g=saturate((floor(t.g*255*intensity/128)+floor(128*limits.w))/255);
        }
        if(i.overlay==2.0)lit*=.06;
    }
    float fog=saturate((i.distance-limits.x)*limits.y)*haze.a;
    if(i.overlay>0)return float4(lit*(1-fog),t.a*saturate(i.overlay));
    if(i.overlay<0)return float4(lerp(lit,haze.rgb,fog),t.a);
    clip(t.a-0.35);
    return float4(lerp(lit,haze.rgb,fog),1);
}
// APE::PaletteEffect::Apply copies green from the blended scene before
// applying the 256-entry palette. The HUD is drawn after this pass.
Texture2D<float4> scene : register(t1);
float4 Fullscreen(uint id:SV_VertexID):SV_Position {
    return float4(id==1?3:-1,id==2?3:-1,0,1);
}
float4 Thermal(float4 p:SV_Position):SV_Target {
    static const float3 colors[16]={
        float3(5,0,10),float3(7,0,60),float3(15,0,100),float3(30,0,150),
        float3(50,0,100),float3(70,10,70),float3(100,10,30),float3(140,30,10),
        float3(180,50,0),float3(200,70,0),float3(220,90,0),float3(240,110,0),
        float3(250,130,0),float3(255,160,0),float3(255,190,150),float3(255,255,255)};
    uint index=(uint)round(scene.Load(int3(p.xy,0)).g*255);
    uint k=index>>4;
    return float4(floor(lerp(colors[k],colors[min(k+1,15u)],(index&15u)/16.0))/255,1);
}
// Instanced soft particles in world space. The camera is relative to
// the emitter. The axis w components hold its volume or hose vector.
struct Particle {float4 pos:SV_Position;float2 uv:TEXCOORD0;float4 color:COLOR;
                 nointerpolation uint4 rect:TEXCOORD1;};
Particle Spray(uint vertex:SV_VertexID,uint id:SV_InstanceID){
    Particle o;
    float2 uv=float2(vertex==1||vertex==4||vertex==5,vertex==2||vertex==3||vertex==5)*2-1;
    float3 span=float3(rightAxis.w,upAxis.w,look.w);
    float3 noise=frac((id+1)*float3(.75487766,.56984029,.32471795))-.5;
    float2 radius;
    float3 p;
    o.rect=(uint4)atlasRect;
    if(eye.w<0&&schedule.x>0){
        float t=frac((id-eye.w*285)/128.0);
        p=span*t+noise*schedule.x*(1+2*t);
        p.y+=schedule.x*t*t;
        radius=schedule.x*(.7+t);
        o.color=float4(1,.4+.6*(1-t),.35,.78*(1-t*t));
    }else if(eye.w<0){
        float t=frac((id-eye.w*128*forceAngle.x/max(length(span),80))/128.0);
        p=span*t+noise*(4+t*t*19);
        p.y+=min(240,length(span)*.33)*t*(1-t);
        o.rect=(uint4)gravityDrag;
        radius=lerp(forceAngle.y,forceAngle.z,t*t)*.5;
        o.color=float4(.85,.94,1,forceAngle.w*(1-.7*t));
        if(id%3==0){
            radius=float2(1.6,2.4);
            o.rect=0;
            o.color.a=.79;
        }
    }else{
        float t=frac(eye.w*(1.15+noise.y*.45)+noise.z);
        float h=span.y;
        float w=min(h,sqrt(span.x*span.z));
        float phase=eye.w*7+id*1.87;
        p=noise*span*(.9-.38*t);
        p.x+=sin(phase+t*4)*w*.11*t;
        p.y=h*(t*(.95+.54*noise.y)-.35);
        radius=float2(w*.29,h*.43)*(1-.67*t);
        o.color=float4(1,.22+.63*(1-t)*(1-t),.045+.1*(1-t),.89*(1-t*t));
        if(o.rect.z>0)o.color.rgb=float3(1,.74+.24*(1-t),.46+.29*(1-t));
        if(id<11){
            o.rect=(uint4)extentLife;
            p.y+=h*(.54+.63*t);
            radius=w*(.34+.33*t);
            o.color=float4(.14,.12,.12,.42*(1-t));
        }else if(id>55){
            o.rect=0;
            p.y+=h*t;
            radius=float2(1.1,2.5);
            o.color=float4(1,.76,.28,1-t);
        }
    }
    float3 v=p-eye.xyz+normalize(rightAxis.xyz)*uv.x*radius.x+normalize(upAxis.xyz)*uv.y*radius.y;
    float z=dot(v,look.xyz);
    o.pos=float4(dot(v,rightAxis.xyz),dot(v,upAxis.xyz),z-3,z);
    o.color.a*=saturate((z-5)/65);
    o.uv=uv;
    return o;
}
float4 Soft(Particle i):SV_Target{
    if(i.rect.z>0){
        float4 t=sampleRect(saturate(i.uv*float2(.5,-.5)+.5),i.rect);
        if(i.color.b>i.color.r)t.rgb=lerp(t.rgb,float3(.85,.94,1),.8);
        t.a*=saturate(7*(1-abs(i.uv.y)));
        return t*i.color;
    }
    float alpha=saturate(1-dot(i.uv,i.uv));
    return float4(i.color.rgb,i.color.a*alpha*alpha);
}
// SimpleParticleSystem constants in disc units. Evaluate from emitter age so
// the same frame can be drawn twice without mutating game or particle state.
struct Sprite {float4 pos:SV_Position; float2 uv:TEXCOORD0; float4 color:COLOR;
               nointerpolation uint4 rect:TEXCOORD1;};
Sprite Emit(uint vertex:SV_VertexID,uint id:SV_InstanceID){
    Sprite o;
    float life=extentLife.w;
    float period=ceil(abs(schedule.x)*life)/abs(schedule.x);
    float age=eye.w;
    if(schedule.x>0){
        age-=id/schedule.x;
        if(age>=0)age-=floor(age/period)*period;
    }
    float birth=eye.w-age;
    float seed=id+1+floor(birth*37);
    float4 rnd=frac(sin(seed*float4(7.11,19.31,1.31,2.98))*4375.53);
    float3 n=frac(sin(seed*float3(1.97,9.87,4.81))*3918.77)-.5;
    if(schedule.z>0)n*=.5/max(.5,length(n));
    float arc=3.14159265*lerp(forceAngle.z,forceAngle.w,rnd.x);
    float angle=6.2831853*rnd.y;
    float3 initial=float3(sin(arc)*cos(angle),cos(arc),sin(arc)*sin(angle))*lerp(forceAngle.x,forceAngle.y,rnd.z);
    // Normal-oriented bursts use azimuth + 8 and elevation sine. Placed
    // emitters keep the original horizontal unit vector in the same slots.
    if(rightAxis.w>4){
        float az=rightAxis.w-8, y=upAxis.w, r=sqrt(saturate(1-y*y));
        float3 normal=float3(sin(az)*r,y,cos(az)*r), tangent=float3(cos(az),0,-sin(az));
        initial=initial.x*tangent+initial.y*normal+initial.z*cross(tangent,normal);
    }
    float time=clamp(age,0,life);
    float drag=gravityDrag.w;
    float travel=drag>.0001?(1-exp(-drag*time))/drag:time;
    float accel=drag>.0001?(time-travel)/drag:time*time*.5;
    float3 p=n*extentLife.xyz+initial*travel+gravityDrag.xyz*accel;
    if(rightAxis.w<=4)p.xz=float2(p.x*rightAxis.w+p.z*upAxis.w,p.z*rightAxis.w-p.x*upAxis.w);
    float t=time/life;
    float2 corner=float2(vertex==1||vertex==4||vertex==5,vertex==2||vertex==3||vertex==5)*2-1;
    float spin=6.2831853*time*lerp(diameterSpin.z,diameterSpin.w,rnd.w);
    float2 xy=float2(corner.x*cos(spin)-corner.y*sin(spin),corner.y*cos(spin)+corner.x*sin(spin));
    float3 offset=(normalize(rightAxis.xyz)*xy.x+normalize(upAxis.xyz)*xy.y)*lerp(diameterSpin.x,diameterSpin.y,t)*.5;
    if(schedule.w>0)offset+=(initial*exp(-drag*time)+gravityDrag.xyz*travel)*schedule.w*corner.y*.5;
    float3 v=(p+offset)*look.w-eye.xyz;
    float z=dot(v,look.xyz);
    o.pos=float4(dot(v,rightAxis.xyz),dot(v,upAxis.xyz),z-3,z);
    o.uv=corner*float2(.5,-.5)+.5;
    o.rect=(uint4)atlasRect;
    o.color=lerp(firstColor,lastColor,t);
    o.color.a*=saturate((z-5)/45);
    if(age<0||age>=life||(schedule.y>0&&birth>=schedule.y))o.pos=float4(0,0,-1,1);
    return o;
}
float4 SpritePS(Sprite i):SV_Target{
    float4 t=sampleRect(saturate(i.uv),i.rect);
    float4 color=t*i.color;
    if(limits.z>0&&limits.w==1)color.g=(floor(t.g*255*76/128)+128)/255;
    return color;
}
)";
        ComPtr<ID3DBlob> vs,ps,blob,error;
        if(FAILED(D3DCompile(src,sizeof(src)-1,nullptr,nullptr,nullptr,"VS","vs_5_0",0,0,&vs,&error))||
           FAILED(D3DCompile(src,sizeof(src)-1,nullptr,nullptr,nullptr,"PS","ps_5_0",0,0,&ps,&error)))return false;
        D3D12_ROOT_PARAMETER args[5]{};
        args[0].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        args[0].Constants.Num32BitValues=16;args[0].ShaderVisibility=D3D12_SHADER_VISIBILITY_VERTEX;
        args[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_SRV;args[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        args[2]=args[0];args[2].Constants={1,0,32};
        args[3]=args[0];args[3].Constants={2,0,8};args[3].ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
        D3D12_DESCRIPTOR_RANGE srv{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,1,1,0,0};
        args[4].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        args[4].DescriptorTable={1,&srv};args[4].ShaderVisibility=D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC signature{5,args,0,nullptr,D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
        if(FAILED(D3D12SerializeRootSignature(&signature,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&error))||
           FAILED(dev->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&root))))return false;
        const D3D12_INPUT_ELEMENT_DESC inputs[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,12,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,20,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"TEXCOORD",1,DXGI_FORMAT_R16G16B16A16_UINT,0,24,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"TEXCOORD",2,DXGI_FORMAT_R16G16B16A16_SINT,1,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"TEXCOORD",3,DXGI_FORMAT_R16G16B16A16_SINT,1,8,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"TEXCOORD",4,DXGI_FORMAT_R16G16B16A16_SINT,1,16,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"TEXCOORD",5,DXGI_FORMAT_R16G16B16A16_SINT,1,24,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"TEXCOORD",6,DXGI_FORMAT_R16G16B16A16_SINT,2,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0},
            {"TEXCOORD",7,DXGI_FORMAT_R16G16B16A16_SINT,3,0,D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,0}};
        D3D12_GRAPHICS_PIPELINE_STATE_DESC p{};
        p.pRootSignature=root.Get();p.VS={vs->GetBufferPointer(),vs->GetBufferSize()};p.PS={ps->GetBufferPointer(),ps->GetBufferSize()};
        p.InputLayout={inputs,10};p.SampleMask=UINT_MAX;p.SampleDesc.Count=1;
        p.RasterizerState.FillMode=D3D12_FILL_MODE_SOLID;p.RasterizerState.CullMode=D3D12_CULL_MODE_NONE;
        p.RasterizerState.DepthClipEnable=TRUE;p.BlendState.RenderTarget[0].RenderTargetWriteMask=D3D12_COLOR_WRITE_ENABLE_ALL;
        p.PrimitiveTopologyType=D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;p.NumRenderTargets=1;
        p.RTVFormats[0]=DXGI_FORMAT_B8G8R8A8_UNORM;p.DSVFormat=DXGI_FORMAT_D32_FLOAT;
        ComPtr<ID3DBlob> full,thermal;
        if(FAILED(D3DCompile(src,sizeof(src)-1,nullptr,nullptr,nullptr,"Fullscreen","vs_5_0",0,0,&full,&error))||
           FAILED(D3DCompile(src,sizeof(src)-1,nullptr,nullptr,nullptr,"Thermal","ps_5_0",0,0,&thermal,&error)))return false;
        auto post=p;
        post.InputLayout={};post.DSVFormat=DXGI_FORMAT_UNKNOWN;
        post.VS={full->GetBufferPointer(),full->GetBufferSize()};
        post.PS={thermal->GetBufferPointer(),thermal->GetBufferSize()};
        if(FAILED(dev->CreateGraphicsPipelineState(&post,IID_PPV_ARGS(&palette))))return false;
        p.DepthStencilState.DepthEnable=TRUE;p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ALL;
        p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS;
        // Opaque first, then additive lights and subtractive shadows. Neither
        // overlay writes depth. Preserve original triangle order per pass.
        std::vector<uint32_t> sorted;
        sorted.reserve(map.indices.size());
        unsigned previous=0;
        for(size_t i=0;i<map.scene.indices.size();i+=3){
            unsigned tag=map.scene.vertices[map.scene.indices[i]].color>>24;
            unsigned pass=tag==130?3u:tag==129?2u:tag==128?1u:0u;
            if(pass<previous)return false;
            sceneCount[pass]+=3;
            previous=pass;
        }
        for(unsigned pass=0;pass<5;++pass){
            const auto first=sorted.size();
            for(size_t i=0;i<map.indices.size();i+=3){
                unsigned tag=map.vertices[map.indices[i]].color>>24;
                if((tag==131?4u:tag==130?3u:tag==129?2u:tag&&tag<=128?1u:0u)==pass)
                    sorted.insert(sorted.end(),map.indices.data()+i,map.indices.data()+i+3);
            }
            firstIndex[pass]=unsigned(first);
            count[pass]=unsigned(sorted.size()-first);
            // Pools need alpha blending even on maps with no translucent scenery.
            const bool bloodPass=pass==3&&!map.game.deaths.meshes.empty();
            if(sorted.size()==first&&(pass==4||!sceneCount[pass])&&!bloodPass)continue;
            if(pass){
                // The light strips share triangles with the opaque world.
                p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS_EQUAL;
                p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
                auto& b=p.BlendState.RenderTarget[0];
                b.BlendEnable=TRUE;b.SrcBlend=D3D12_BLEND_SRC_ALPHA;b.DestBlend=D3D12_BLEND_ONE;
                if(pass==3)b.DestBlend=D3D12_BLEND_INV_SRC_ALPHA;
                // Approximate the PS2 light-buffer multiplication on the
                // receiving surface without whitening its diffuse texture.
                if(pass==4)b.SrcBlend=D3D12_BLEND_DEST_COLOR;
                b.BlendOp=pass==2?D3D12_BLEND_OP_REV_SUBTRACT:D3D12_BLEND_OP_ADD;
                b.SrcBlendAlpha=D3D12_BLEND_ZERO;b.DestBlendAlpha=D3D12_BLEND_ONE;b.BlendOpAlpha=D3D12_BLEND_OP_ADD;
            }
            // The projected light mesh retriangulates the receiving surface.
            // Cover D32 interpolation error without biasing props or particles.
            auto state=p;
            if(pass==4)state.RasterizerState.DepthBias=-4;
            if(FAILED(dev->CreateGraphicsPipelineState(&state,IID_PPV_ARGS(&pso[pass]))))return false;
        }
        if(!map.game.hazards.empty()||map.game.events.initialized){
            ComPtr<ID3DBlob> spray,soft;
            if(FAILED(D3DCompile(src,sizeof(src)-1,nullptr,nullptr,nullptr,"Spray","vs_5_0",0,0,&spray,&error))||
               FAILED(D3DCompile(src,sizeof(src)-1,nullptr,nullptr,nullptr,"Soft","ps_5_0",0,0,&soft,&error)))return false;
            p.InputLayout={};
            p.DepthStencilState.DepthFunc=D3D12_COMPARISON_FUNC_LESS;
            p.VS={spray->GetBufferPointer(),spray->GetBufferSize()};
            p.PS={soft->GetBufferPointer(),soft->GetBufferSize()};
            p.DepthStencilState.DepthWriteMask=D3D12_DEPTH_WRITE_MASK_ZERO;
            auto& b=p.BlendState.RenderTarget[0];
            b.BlendEnable=TRUE;b.SrcBlend=D3D12_BLEND_SRC_ALPHA;b.DestBlend=D3D12_BLEND_INV_SRC_ALPHA;
            b.BlendOp=b.BlendOpAlpha=D3D12_BLEND_OP_ADD;
            b.SrcBlendAlpha=D3D12_BLEND_ZERO;b.DestBlendAlpha=D3D12_BLEND_ONE;
            if(FAILED(dev->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&particles))))return false;
            if(!map.game.events.emitters.empty()){
                ComPtr<ID3DBlob> emit,sprite;
                if(FAILED(D3DCompile(src,sizeof(src)-1,nullptr,nullptr,nullptr,"Emit","vs_5_0",0,0,&emit,&error))||
                   FAILED(D3DCompile(src,sizeof(src)-1,nullptr,nullptr,nullptr,"SpritePS","ps_5_0",0,0,&sprite,&error)))return false;
                p.VS={emit->GetBufferPointer(),emit->GetBufferSize()};
                p.PS={sprite->GetBufferPointer(),sprite->GetBufferSize()};
                for(auto& state:sprites){
                    if(FAILED(dev->CreateGraphicsPipelineState(&p,IID_PPV_ARGS(&state))))return false;
                    if(b.DestBlend==D3D12_BLEND_ONE)b.SrcBlend=D3D12_BLEND_ONE;
                    b.DestBlend=D3D12_BLEND_ONE;
                }
            }
        }
        D3D12_DESCRIPTOR_HEAP_DESC heap{D3D12_DESCRIPTOR_HEAP_TYPE_DSV,1,D3D12_DESCRIPTOR_HEAP_FLAG_NONE,0};
        if(FAILED(dev->CreateDescriptorHeap(&heap,IID_PPV_ARGS(&dsv))))return false;
        D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width=w;desc.Height=h;desc.DepthOrArraySize=desc.MipLevels=1;
        desc.Format=p.DSVFormat;desc.SampleDesc.Count=1;desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        D3D12_HEAP_PROPERTIES props{D3D12_HEAP_TYPE_DEFAULT};
        D3D12_CLEAR_VALUE clear{};clear.Format=p.DSVFormat;clear.DepthStencil.Depth=1;
        if(FAILED(dev->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_DEPTH_WRITE,&clear,IID_PPV_ARGS(&depth))))return false;
        dev->CreateDepthStencilView(depth.Get(),nullptr,dsv->GetCPUDescriptorHandleForHeapStart());
        const uint32_t zeros[8]{};
        if(!Upload(zeroPose,zeros,sizeof(zeros)))return false;
        if(!map.cine.poses.empty()&&(!Upload(cinematic,map.cine.poses.data(),map.cine.poses.size()*2)||
           !Prepare(scene,map.scene)))return false;
        if(!Prepare(actors,map.people)||!Prepare(pistol,map.pistol)||!Prepare(shield,map.shield))return false;
        for(unsigned i=2;i<map.equipment.size();++i)if(!Prepare(equipment[i],map.equipment[i]))return false;
        return Upload(vertex,map.vertices.data(),map.vertices.size()*sizeof(Vertex))&&
               Upload(index,sorted.data(),sorted.size()*4)&&Upload(atlas,map.atlas.data(),map.atlas.size());
    }
};

// Keep recoil and authored environmental shake out of the walker's collision
// and weapon queries. The two displacement axes are in camera space.
inline Vec CameraMotion(const Events& events,Vec eye,Vec right,Vec up){
    float x=0,y=0;
    for(const auto& shake:events.shakes)if(events.Active(shake.id)){
        const auto& e=events.entities[shake.id];
        const auto& d=shake.data;
        const float age=events.Age(shake.id);
        const bool push=e.kind=="CameraPush";
        const float duration=d[1]>0?d[1]:push?.22f:0;
        if(duration>0&&age>=duration)continue;
        float weight=std::clamp((d[3]-Length(eye-e.position))/(d[3]-d[2]),0.f,1.f)*d[0];
        if(push)y-=weight*std::sin(age*3.14159265f/duration);
        else{
            if(duration>0)weight*=1-age/duration;
            x+=weight*d[4]*std::sin(71*age);
            y+=weight*d[5]*std::sin(93*age);
        }
    }
    return Direction(right)*std::clamp(x,-2.f,2.f)+Direction(up)*std::clamp(y,-2.f,2.f);
}

inline std::array<float,32> SceneLights(const Game& game,Vec eye,Vec right,Vec up,Vec look){
    const auto& events=game.events;
    std::array<float,32> result{};
    float priority[4]{};
    right=Direction(right);up=Direction(up);
    auto add=[&](Vec p,Vec color,float nearRadius,float radius,float intensity){
        Vec offset=p-eye;
        float z=Dot(offset,look);
        if(z < -radius||intensity<=0)return;
        const float score=intensity*radius/(radius+Length(offset));
        int slot=int(std::min_element(priority,priority+4)-priority);
        if(score<=priority[slot])return;
        priority[slot]=score;
        float* l=result.data()+8*slot;
        l[0]=Dot(offset,right);l[1]=Dot(offset,up);l[2]=z;l[3]=radius;
        l[4]=color.x*intensity;l[5]=color.y*intensity;l[6]=color.z*intensity;
        l[7]=1/std::max(1.f,radius-nearRadius);
    };
    for(const auto& lamp:events.lamps){
        unsigned id=lamp.source.id;
        if(!events.Active(id))continue;
        const auto& d=lamp.source.data;
        const float intensity=d[3]*events.LampScale(lamp);
        add(events.entities[id].position,{d[0],d[1],d[2]},d[4],d[5],intensity*.55f);
    }
    for(const auto& v:events.volumes)if(events.Active(v.id)&&events.entities[v.id].kind=="Explosion")
        add(events.entities[v.id].position,{1,.48f,.14f},120,780*v.data[0],1.7f-4*events.Age(v.id));
    for(const auto& b:game.bursts)if(b.preset==Events::Pipe||b.preset==Events::Riot||b.preset==Events::Flame)
        add(b.center,{1,.58f,.27f},100,570,1.5f-4*b.age);
    if(game.player.flash>0)add(eye+look*60,{1,.76f,.4f},20,330,game.player.flash);
    for(auto i:game.people){
        const auto& a=game.actors[i];
        if(a.alive&&a.sinceAction<.07f&&(a.action==1||a.action==2))
            add(events.entities[i].position+Vec{0,140,0},{1,.71f,.38f},30,290,1-a.sinceAction/.07f);
    }
    return result;
}

inline bool Draw(ID3D12Device* dev,ID3D12GraphicsCommandList* list,D3D12_CPU_DESCRIPTOR_HANDLE rtv,
                 unsigned width,unsigned height,std::shared_ptr<Gpu>& frame){
    static std::weak_ptr<Gpu> cached;
    if(!active||!width||!height)return false;
    auto gpu=cached.lock();
    auto& map=*active;
    if(!gpu||gpu->owner!=dev||gpu->version!=revision||gpu->w!=width||gpu->h!=height){
        try{
            gpu=std::make_shared<Gpu>();
            if(!gpu->Init(dev,width,height,map))return false;
        }catch(const std::bad_alloc&){return false;}
        cached=gpu;
    }
    // The backend releases this reference after the frame fence signals.
    frame=gpu;
    const auto feet=map.walker.feet;
    const float s=std::sin(map.yaw),c=std::cos(map.yaw),u=std::sin(map.pitch),v=std::cos(map.pitch);
    const auto& game=map.game;
    const auto& player=game.player;
    const auto& movie=map.cine;
    const bool scripted=movie.active||movie.ending;
    const bool thermal=game.events.ThermalActive()&&!scripted;
    const auto output=rtv;
    if(thermal){
        if(!gpu->PrepareThermal())return false;
        rtv=gpu->thermalRtv->GetCPUDescriptorHandleForHeapStart();
    }
    auto eye=scripted?movie.eye:feet+Vec{0,game.eyeHeight,0};
    const auto look=scripted?movie.forward:Vec{s*v,u,c*v};
    const float sy=movie.active?1.f/std::tan(movie.fov*.00872664626f):
        (movie.ending?1.f:player.zoom)/std::tan(std::clamp(map.fov,40u,100u)*.00872664626f);
    const auto right=(scripted?Direction(Cross(movie.up,look)):Vec{c,0,-s})*(sy*float(height)/float(width));
    const auto up=(scripted?movie.up:Vec{-s*u,v,-c*u})*sy;
    if(!scripted)eye=eye+CameraMotion(game.events,eye,right,up);
    const float cam[16]={eye.x,eye.y,eye.z,1,right.x,right.y,right.z,0,up.x,up.y,up.z,0,look.x,look.y,look.z,0};
    const float sky[4]={0.39f,0.47f,0.55f,1};
    auto depth=gpu->dsv->GetCPUDescriptorHandleForHeapStart();
    const float black[4]={0,0,0,1};
    list->ClearRenderTargetView(rtv,thermal?black:sky,0,nullptr);
    list->ClearDepthStencilView(depth,D3D12_CLEAR_FLAG_DEPTH,1,0,0,nullptr);
    list->OMSetRenderTargets(1,&rtv,FALSE,&depth);
    D3D12_VIEWPORT viewport{0,0,float(width),float(height),0,1};
    D3D12_RECT sc{0,0,LONG(width),LONG(height)};
    list->RSSetViewports(1,&viewport);list->RSSetScissorRects(1,&sc);
    list->SetGraphicsRootSignature(gpu->root.Get());
    const auto& events=game.events;
    float atmosphere[8]={.39f,.47f,.55f,1,3000,1.f/26000,0,0};
    float smoke=0,smokeColor=1;
    for(const auto& volume:events.volumes)if(events.Active(volume.id)){
        const auto& e=events.entities[volume.id];
        const auto& v=volume.data;
        if(e.kind=="FogController"){
            atmosphere[0]=v[3];atmosphere[1]=v[4];atmosphere[2]=v[5];
            atmosphere[3]=v[2];atmosphere[4]=v[0];atmosphere[5]=1.f/(v[1]-v[0]);
        }else if(e.kind=="SmokeRoom"){
            Vec d=eye-e.position;
            float edge=100;
            for(int i=0;i<3;++i){
                Vec axis{e.matrix[i*4],e.matrix[i*4+1],e.matrix[i*4+2]};
                edge=std::min(edge,v[i]*.5f-std::abs(Dot(d,axis)));
            }
            float density=v[3]*std::clamp(edge/65,0.f,1.f);
            if(density>smoke){
                smoke=density;
                smokeColor=v[4]==0&&v[5]==0?1.f:v[4];
            }
        }
    }
    if(!map.distanceFog)atmosphere[3]=0;
    if(smoke>0){
        const float t=std::min(1.f,smoke);
        const float room[6]={.27f*smokeColor,.26f*smokeColor,.25f*smokeColor,.94f,45,std::min(2.f,smoke)/820};
        for(unsigned i=0;i<6;++i)atmosphere[i]+=(room[i]-atmosphere[i])*t;
    }
    if(thermal){
        // DoThermoVision overrides the smoke-room and normal fog controllers.
        const float goggles[8]={0,0,0,1,5000,.001f,1,-1};
        std::copy_n(goggles,8,atmosphere);
    }
    list->SetGraphicsRoot32BitConstants(3,8,atmosphere,0);
    auto lights=SceneLights(game,eye,right,up,look);
    const std::array<float,32> unlit{};
    list->SetGraphicsRoot32BitConstants(2,32,(map.sceneryLights?lights:unlit).data(),0);
    list->SetGraphicsRoot32BitConstants(0,16,cam,0);list->SetGraphicsRootShaderResourceView(1,gpu->atlas->GetGPUVirtualAddress());
    D3D12_VERTEX_BUFFER_VIEW vb{gpu->vertex->GetGPUVirtualAddress(),UINT(map.vertices.size()*sizeof(Vertex)),sizeof(Vertex)};
    D3D12_INDEX_BUFFER_VIEW ib{gpu->index->GetGPUVirtualAddress(),UINT(map.indices.size()*4),DXGI_FORMAT_R32_UINT};
    list->IASetVertexBuffers(0,1,&vb);list->IASetIndexBuffer(&ib);list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    gpu->BindPose(list);
    for(unsigned pass:{0u,4u,1u,2u})if(gpu->count[pass]){
        if(pass==4&&!map.sceneryLights)continue;
        list->SetPipelineState(gpu->pso[pass].Get());
        list->DrawIndexedInstanced(gpu->count[pass],1,gpu->firstIndex[pass],0,0);
    }
    list->SetPipelineState(gpu->pso[0].Get());
    list->SetGraphicsRoot32BitConstants(2,32,(map.actorLights?lights:unlit).data(),0);
    if(movie.active){
        const UINT bytes=UINT(map.scene.vertices.size()*8);
        if(!gpu->cinematic||!bytes||size_t(movie.frame+2)*bytes>movie.poses.size()*2)return false;
        const auto start=gpu->cinematic->GetGPUVirtualAddress()+size_t(movie.frame)*bytes;
        D3D12_VERTEX_BUFFER_VIEW keys[]={{start,bytes,8},{start+bytes,bytes,8}};
        list->IASetVertexBuffers(2,2,keys);
        gpu->scene.Bind(list,map.scene);
        float local[16];std::memcpy(local,cam,sizeof(cam));
        local[0]-=movie.base.x;local[1]-=movie.base.y;local[2]-=movie.base.z;
        local[11]=movie.blend;local[15]=-1;
        list->SetGraphicsRoot32BitConstants(0,16,local,0);
        for(unsigned pass=0,first=0;pass<4;++pass)if(gpu->sceneCount[pass]){
            list->SetPipelineState(gpu->pso[pass].Get());
            list->DrawIndexedInstanced(gpu->sceneCount[pass],1,first,0,0);
            first+=gpu->sceneCount[pass];
        }
    }else if(!map.people.ranges.empty()){
        gpu->actors.Bind(list,map.people);
        const UINT laneBytes=map.people.motion.empty()?0:UINT(map.people.vertices.size()*32);
        UINT bound=~0u;
        for(size_t i=0;i<map.people.ranges.size();++i){
            const auto& row=map.people.ranges[i];
            if(int(row.actor)==game.carried)continue;
            const auto& body=game.actors[row.actor];
            const auto& entity=game.events.entities[row.actor];
            const bool character=entity.kind=="Character";
            const bool truck=AI::IsTruck(entity);
            if(!game.events.Active(row.actor)&&!(entity.Rubble()&&game.events.Defeated(row.actor)))continue;
            if((character||truck)&&!body.alive)continue;
            auto pos=entity.position;
            // Authoring space faces -Z. Transform the view into model space.
            const float cs=character?-std::cos(body.yaw):truck?std::cos(body.yaw):1.f;
            const float sn=character?-std::sin(body.yaw):truck?std::sin(body.yaw):0.f;
            float local[16];
            std::memcpy(local,cam,sizeof(cam));
            local[0]-=pos.x;local[1]-=pos.y;local[2]-=pos.z;
            for(unsigned j=0;j<16;j+=4){
                const float x=local[j],z=local[j+2];
                local[j]=cs*x-sn*z;local[j+2]=sn*x+cs*z;
            }
            UINT lane=0;
            if(character&&!map.people.poses.empty()){
                const auto sample=game.Sample(row.actor,map.people.poses[i]);
                lane=sample.lane;local[11]=sample.frame;local[15]=sample.weight;
            }else if(laneBytes&&body.motion>0){
                if(entity.Rubble()&&!game.events.Defeated(row.actor))lane=2;
                local[11]=body.stride;local[15]=body.motion;
            }
            if(lane!=bound){gpu->BindPose(list,gpu->actors.motion.Get(),laneBytes,lane);bound=lane;}
            if(thermal){
                const float heat=character?.8f:0.f;
                list->SetGraphicsRoot32BitConstants(3,1,&heat,7);
            }
            list->SetGraphicsRoot32BitConstants(0,16,local,0);
            list->DrawIndexedInstanced(row.count,1,row.first,0,0);
        }
        if(thermal)list->SetGraphicsRoot32BitConstants(3,1,&atmosphere[7],7);
    }
    if(!movie.active){
        try{if(!gpu->DrawBodies(list,map,cam,frame,thermal))return false;}
        catch(const std::bad_alloc&){return false;}
    }
    if(!movie.active&&!game.throws.empty()){
        gpu->BindPose(list);
        for(const auto& t:game.throws){
            const auto& model=map.equipment[t.item];
            if(!model.projectile)continue;
            gpu->equipment[t.item].Bind(list,model);
            // Rotate the camera into the item's bind pose. Keep the authored
            // centimetre scale and scene depth, excluding the player's hands.
            const float a=t.resting?1.5707963f:t.life*7;
            const float ca=std::cos(a),sa=std::sin(a);
            auto rotate=[&](Vec d){return Vec{d.x,d.y*ca+d.z*sa,d.z*ca-d.y*sa};};
            Vec p=model.center+rotate(eye-t.pos),r=rotate(right),u0=rotate(up),l=rotate(look);
            const float local[16]={p.x,p.y,p.z,1,r.x,r.y,r.z,0,u0.x,u0.y,u0.z,0,l.x,l.y,l.z,0};
            list->SetGraphicsRoot32BitConstants(0,16,local,0);
            list->DrawIndexedInstanced(model.projectile,1,0,0,0);
        }
    }
    // Draw transparent scenery after actors so a fence cannot hide an
    // entire character or blend into the background behind the character.
    if(gpu->count[3]){
        list->SetGraphicsRoot32BitConstants(0,16,cam,0);
        list->SetGraphicsRoot32BitConstants(2,32,(map.sceneryLights?lights:unlit).data(),0);
        list->SetGraphicsRootShaderResourceView(1,gpu->atlas->GetGPUVirtualAddress());
        list->IASetVertexBuffers(0,1,&vb);list->IASetIndexBuffer(&ib);
        gpu->BindPose(list);
        list->SetPipelineState(gpu->pso[3].Get());
        list->DrawIndexedInstanced(gpu->count[3],1,gpu->firstIndex[3],0,0);
        list->SetPipelineState(gpu->pso[0].Get());
    }
    auto drawSprite=[&](const Events::Emitter& fx,const float (&local)[16]){
        const auto& p=fx.data;
        if((p[24]<0||p[25]>0)&&local[3]>=p[3]+p[25])return;
        list->SetPipelineState(gpu->sprites[fx.additive].Get());
        list->SetGraphicsRoot32BitConstants(0,16,local,0);
        list->SetGraphicsRoot32BitConstants(2,32,p.data(),0);
        list->DrawInstanced(6,UINT(std::ceil(p[24]<0?-p[24]:p[24]*p[3])),0,0);
    };
    if(gpu->particles&&(movie.active||(game.events.ready&&player.health>0))){
            list->SetPipelineState(gpu->particles.Get());
            list->SetGraphicsRootShaderResourceView(1,gpu->atlas->GetGPUVirtualAddress());
            float surface[32]={0,0,0,0,750,6,32,.61f};
            for(const auto& fx:events.emitters){
                const auto& p=fx.data;
                if(fx.id==Events::Smoke)std::copy_n(p.data()+28,4,surface);
                if(fx.id==Events::Flame)std::copy_n(p.data()+28,4,surface+28);
                if(fx.id==Events::Spray){
                    surface[4]=(p[4]+p[5])*.5f;
                    surface[5]=p[20];surface[6]=p[21];surface[7]=p[15];
                    std::copy_n(p.data()+28,4,surface+8);
                }
            }
            list->SetGraphicsRoot32BitConstants(2,32,surface,0);
            auto emit=[&](Vec pos,Vec span,float time){
                Vec offset=eye-pos;
                if(Dot(offset,offset)>5000*5000||Dot(offset,look)>Length(span))return;
                const float local[16]={offset.x,offset.y,offset.z,time,right.x,right.y,right.z,span.x,
                    up.x,up.y,up.z,span.y,look.x,look.y,look.z,span.z};
                list->SetGraphicsRoot32BitConstants(0,16,local,0);
                list->DrawInstanced(6,time<0?128:72,0,0);
            };
            for(auto i:game.hazards)if(game.events.Active(i)){
                auto& fire=game.events.entities[i];
                float size=std::max(.2f,1-game.actors[i].water*.18f);
                emit(fire.position,fire.fireSize*size,game.flameClock+.13f*i);
            }
            for(auto& f:game.fires)emit(f.center+Vec{0,30,0},Vec{175,100,175}*std::min(1.f,f.life),game.flameClock);
            for(auto i:game.people)if(game.actors[i].spraying){
                unsigned target=unsigned(game.actors[i].brain.hose);
                if(!game.events.Active(target))continue;
                Vec from=game.events.entities[i].position+Vec{0,110,0};
                Vec to=game.events.entities[target].position;
                from=from+Direction(to-from)*26;
                emit(from,to-from,-game.flameClock-1);
            }
            for(const auto& volume:events.volumes)if(events.Active(volume.id)){
                const auto& e=events.entities[volume.id];
                if(e.kind!="FireJet")continue;
                list->SetGraphicsRoot32BitConstants(2,1,&volume.data[1],0);
                emit(e.position,e.forward*volume.data[0],-game.flameClock-1);
            }
            auto drawFx=[&](const Events::Emitter& fx,Vec at,float age,float scale,Vec forward,Vec normal=Vec{}){
                const Vec d=eye-at;
                const bool oriented=Dot(normal,normal)>.5f;
                const float local[16]={d.x,d.y,d.z,age,right.x,right.y,right.z,oriented?8.f+std::atan2(normal.x,normal.z):forward.z,
                    up.x,up.y,up.z,oriented?normal.y:forward.x,look.x,look.y,look.z,scale};
                drawSprite(fx,local);
            };
            for(const auto& fx:events.emitters){
                if(fx.id>=0){
                    if(!events.Active(fx.id))continue;
                    const auto& e=events.entities[fx.id];
                    float age=events.Age(fx.id);
                    if((e.bits&1)&&fx.data[25]==0&&fx.data[24]>0)age+=movie.Seconds();
                    drawFx(fx,e.position,age,1,e.forward);
                    continue;
                }
                int group=Events::PresetGroup(fx.id);
                if(group==Events::Blast)for(const auto& volume:events.volumes){
                    const auto& e=events.entities[volume.id];
                    if(e.kind=="Explosion"&&events.Active(volume.id))
                        drawFx(fx,e.position,events.Age(volume.id),volume.data[0],{0,0,1});
                }
                if(group==Events::Trail)for(const auto& t:game.throws)if(t.item==Player::Molotov)
                    drawFx(fx,t.pos,std::fmod(game.flameClock,2.f)+1,1,{0,0,1});
                if(group==Events::Splash)for(auto i:game.people)if(game.actors[i].spraying){
                    unsigned target=unsigned(game.actors[i].brain.hose);
                    if(events.Active(target))drawFx(fx,events.entities[target].position,
                        std::fmod(game.flameClock,.55f),.24f,{0,0,1});
                }
                for(const auto& b:game.bursts)if(b.preset==group)
                    drawFx(fx,b.center,b.age,b.preset==Events::Blast?.65f:1.f,{0,0,1},b.normal);
            }
            list->SetPipelineState(gpu->pso[0].Get());
    }
    if(!scripted&&game.events.ready&&player.health>0){
        auto& mesh=player.shield?map.shield:player.weapon==1?map.pistol:map.equipment[player.weapon];
        if(!mesh.indices.empty()){
            auto& buffers=player.shield?gpu->shield:player.weapon==1?gpu->pistol:gpu->equipment[player.weapon];
            list->ClearDepthStencilView(depth,D3D12_CLEAR_FLAG_DEPTH,1,0,0,nullptr);
            buffers.Bind(list,mesh);
            const auto& clip=mesh.weaponClips[player.Raising()?2:player.reloading?1:0];
            const float age=player.reloading?player.ReloadAge():player.fireAge;
            const bool animated=buffers.motion&&!clip.times.empty()&&(player.reloading||age<clip.times.back());
            const bool legacy=player.reloading&&buffers.motion&&mesh.weaponClips[0].times.empty()&&game.events.may;
            gpu->BindPose(list,buffers.motion.Get(),legacy?UINT(mesh.vertices.size()*32):0,player.Raising()?1:0);
            float frame=legacy?player.ReloadFrame():0.f;
            Vec muzzle{};
            if(animated){
                // Use the two cinematic vertex streams for the original nonuniform KFNM keys.
                const float t=std::clamp(age,0.f,clip.times.back());
                const auto next=std::lower_bound(clip.times.begin()+1,clip.times.end(),t);
                const unsigned first=unsigned(next-clip.times.begin()-1);
                frame=(t-clip.times[first])/(*next-clip.times[first]);
                if(!player.reloading)
                    muzzle=mesh.muzzles[first]*(1-frame)+mesh.muzzles[first+1]*frame;
                const UINT bytes=UINT(mesh.vertices.size()*8);
                const auto start=buffers.motion->GetGPUVirtualAddress()+size_t(clip.first+first)*bytes;
                D3D12_VERTEX_BUFFER_VIEW keys[]={{start,bytes,8},{start+bytes,bytes,8}};
                list->IASetVertexBuffers(2,2,keys);
            }
            const float fy=142.f*player.zoom/std::clamp(map.weaponFov,50u,200u),fx=fy*float(height)/float(width);
            const float swing=std::sin(game.swing*3.14159265f);
            const float kick=animated?0.f:player.recoil;
            const bool lcd=player.weapon==Player::Taser&&!player.shield;
            const float weapon[16]={swing*10,player.reloading&&!legacy&&!animated?12.f:-kick*2+swing*7,
                                    kick*4-swing*8,lcd?20*std::fmod(game.flameClock,1.f):1.f,
                                    fx,0,0,lcd?-1.f-float(player.ammo):0.f,0,fy,0,frame,0,0,1,animated?-1.f:legacy?1.f:0.f};
            list->SetGraphicsRoot32BitConstants(0,16,weapon,0);
            // Particle draws reused these constants. Restore the same scene
            // lights for the first-person model, including muzzle flashes.
            list->SetGraphicsRoot32BitConstants(2,32,(map.actorLights?lights:unlit).data(),0);
            if(thermal){
                const float heat=.6f;
                list->SetGraphicsRoot32BitConstants(3,1,&heat,7);
            }
            list->DrawIndexedInstanced(UINT(mesh.indices.size()),1,0,0,0);
            if(muzzle.z>0&&player.flash>0&&gpu->particles){
                if(thermal){
                    const float heat=1;
                    list->SetGraphicsRoot32BitConstants(3,1,&heat,7);
                }
                const int group=player.weapon==Player::Shotgun?Events::Shotgun:
                    player.weapon==Player::Taser?Events::Taser:Events::Pistol;
                list->SetGraphicsRootShaderResourceView(1,gpu->atlas->GetGPUVirtualAddress());
                const float local[16]={weapon[0]-muzzle.x,weapon[1]-muzzle.y,weapon[2]-muzzle.z,age,
                    fx,0,0,8,0,fy,0,0,0,0,1,1};
                for(const auto& emitter:events.emitters)
                    if(Events::PresetGroup(emitter.id)==group)drawSprite(emitter,local);
            }
        }
    }
    if(thermal)gpu->ApplyPalette(list,output);
    else list->OMSetRenderTargets(1,&rtv,FALSE,nullptr);
    return true;
}
}
