// Private offscreen test. Run from the installed xbe-runtime directory.
// Usage: test_xbe_roll_call_gpu <output-directory> [--warp]
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#include "xbe_roll_call.h"
#include "xbe_roll_call_render.h"

namespace {
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
constexpr unsigned width=960, height=540;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
void Hr(HRESULT hr){
    if(FAILED(hr)){std::fprintf(stderr,"HRESULT %08X\n",unsigned(hr));std::exit(1);}
}

struct Capture {
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12DescriptorHeap> heap;
    ComPtr<ID3D12Resource> target, readback;
    ComPtr<ID3D12Fence> fence;
    ComPtr<ID3D12InfoQueue> messages;
    std::shared_ptr<roll_call::Gpu> frame;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT64 serial=0, bytes=0;
    HANDLE event=nullptr;

    explicit Capture(bool warp){
        ComPtr<ID3D12Debug> debug;
        if(SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug))))debug->EnableDebugLayer();
        ComPtr<IDXGIFactory4> factory;
        Hr(CreateDXGIFactory2(0,IID_PPV_ARGS(&factory)));
        ComPtr<IDXGIAdapter1> adapter;
        if(warp)Hr(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter)));
        Hr(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device)));
        if(!warp)Hr(factory->EnumAdapterByLuid(device->GetAdapterLuid(),IID_PPV_ARGS(&adapter)));
        DXGI_ADAPTER_DESC1 desc{};
        Hr(adapter->GetDesc1(&desc));
        CHECK(bool(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)==warp);
        device.As(&messages);
        std::printf("Roll Call %s: %ls, debug=%d\n",warp?"WARP":"hardware",desc.Description,int(bool(debug)));
        D3D12_COMMAND_QUEUE_DESC q{};
        Hr(device->CreateCommandQueue(&q,IID_PPV_ARGS(&queue)));
        Hr(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)));
        Hr(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&list)));
        Hr(list->Close());
        Hr(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)));
        event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        CHECK(event);

        D3D12_DESCRIPTOR_HEAP_DESC h{};
        h.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;h.NumDescriptors=1;
        Hr(device->CreateDescriptorHeap(&h,IID_PPV_ARGS(&heap)));
        D3D12_RESOURCE_DESC d{};
        d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        d.Width=width;d.Height=height;d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;
        d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        D3D12_HEAP_PROPERTIES props{D3D12_HEAP_TYPE_DEFAULT};
        Hr(device->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_RENDER_TARGET,
                                           nullptr,IID_PPV_ARGS(&target)));
        device->CreateRenderTargetView(target.Get(),nullptr,heap->GetCPUDescriptorHandleForHeapStart());
        device->GetCopyableFootprints(&d,0,1,0,&footprint,nullptr,nullptr,&bytes);
        d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;d.Width=bytes;d.Height=1;
        d.Format=DXGI_FORMAT_UNKNOWN;d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;d.Flags=D3D12_RESOURCE_FLAG_NONE;
        props.Type=D3D12_HEAP_TYPE_READBACK;
        Hr(device->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&d,D3D12_RESOURCE_STATE_COPY_DEST,
                                           nullptr,IID_PPV_ARGS(&readback)));
    }
    ~Capture(){CloseHandle(event);}

    void Render(){
        Hr(allocator->Reset());
        Hr(list->Reset(allocator.Get(),nullptr));
        const auto rtv=heap->GetCPUDescriptorHandleForHeapStart();
        const float clear[]={0,0,0,1};
        list->ClearRenderTargetView(rtv,clear,0,nullptr);
        CHECK(roll_call::Draw(device.Get(),list.Get(),rtv,width,height,frame));
        CHECK(frame);
        D3D12_RESOURCE_BARRIER b{};
        b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition={target.Get(),D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,
                      D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_COPY_SOURCE};
        list->ResourceBarrier(1,&b);
        D3D12_TEXTURE_COPY_LOCATION src{target.Get(),D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX};
        D3D12_TEXTURE_COPY_LOCATION dst{readback.Get(),D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT};
        dst.PlacedFootprint=footprint;
        list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
        std::swap(b.Transition.StateBefore,b.Transition.StateAfter);
        list->ResourceBarrier(1,&b);
        Hr(list->Close());
        ID3D12CommandList* lists[]={list.Get()};
        queue->ExecuteCommandLists(1,lists);
        Hr(queue->Signal(fence.Get(),++serial));
        Hr(fence->SetEventOnCompletion(serial,event));
        CHECK(WaitForSingleObject(event,30000)==WAIT_OBJECT_0);
        Hr(device->GetDeviceRemovedReason());
        CHECK(fence->GetCompletedValue()>=serial);
        if(messages){
            for(UINT64 i=0;i<messages->GetNumStoredMessages();++i){
                SIZE_T n=0;Hr(messages->GetMessage(i,nullptr,&n));
                std::vector<uint8_t> storage(n);
                auto* m=reinterpret_cast<D3D12_MESSAGE*>(storage.data());
                Hr(messages->GetMessage(i,m,&n));
                if(m->Severity<=D3D12_MESSAGE_SEVERITY_WARNING)std::fprintf(stderr,"D3D12: %s\n",m->pDescription);
                CHECK(m->Severity>D3D12_MESSAGE_SEVERITY_ERROR);
            }
            messages->ClearStoredMessages();
        }
    }

    bool Save(const fs::path& output,std::vector<uint8_t>* image=nullptr){
        BITMAPFILEHEADER file{};
        BITMAPINFOHEADER info{};
        info.biSize=sizeof(info);info.biWidth=width;info.biHeight=-LONG(height);
        info.biPlanes=1;info.biBitCount=32;info.biCompression=BI_RGB;info.biSizeImage=width*height*4;
        file.bfType=0x4d42;file.bfOffBits=sizeof(file)+sizeof(info);file.bfSize=file.bfOffBits+info.biSizeImage;
        std::ofstream stream(output,std::ios::binary);
        stream.write(reinterpret_cast<const char*>(&file),sizeof(file));
        stream.write(reinterpret_cast<const char*>(&info),sizeof(info));
        void* mapped=nullptr;
        D3D12_RANGE range{0,SIZE_T(bytes)};
        Hr(readback->Map(0,&range,&mapped));
        auto* pixels=static_cast<const uint8_t*>(mapped)+footprint.Offset;
        unsigned changed=0;
        if(image)image->resize(width*height*4);
        for(unsigned y=0;y<height;++y){
            auto* row=pixels+size_t(y)*footprint.Footprint.RowPitch;
            if(image)std::memcpy(image->data()+y*width*4,row,width*4);
            stream.write(reinterpret_cast<const char*>(row),width*4);
            for(unsigned x=0;x<width;++x)if(std::memcmp(pixels,row+4*x,3))++changed;
        }
        D3D12_RANGE noWrites{};
        readback->Unmap(0,&noWrites);
        stream.close();CHECK(stream);
        std::printf("  %u/%u pixels differ from top-left RGB\n",changed,width*height);
        return changed!=0;
    }
};
}

int wmain(int argc,wchar_t** argv){
    std::setvbuf(stdout,nullptr,_IONBF,0);
    fs::path output;
    bool warp=false;
    for(int i=1;i<argc;++i){
        if(!std::wcscmp(argv[i],L"--warp"))warp=true;
        else if(output.empty())output=argv[i];
        else return 2;
    }
    if(output.empty()){std::fprintf(stderr,"Usage: test_xbe_roll_call_gpu <output-directory> [--warp]\n");return 2;}
    const auto& maps=roll_call::Installed();
    CHECK(!maps.empty());
    fs::create_directories(output);
    Capture capture(warp);
    unsigned rendered=0;
    for(auto entry:maps){
        std::printf("%s\n",entry.path);
        CHECK(roll_call::Open(entry));
        auto& map=*roll_call::active;
        auto& game=map.game;
        if(!entry.may&&entry.kind==roll_call::Kind::Mission){
            CHECK(map.cine.active);
            auto clips=output/"cinematics";fs::create_directories(clips);
            for(int i=0;i<4;++i){
                CHECK(map.cine.Step(map.cine.duration*(i?.24f:.08f),game.events));
                capture.Render();
                CHECK(capture.Save(clips/(std::string(entry.label)+"-"+std::to_string(i)+".bmp")));
            }
            CHECK(!map.cine.Step(map.cine.duration*.25f,game.events));
            CHECK(!game.events.Active(map.cine.actor));
        }
        for(int n=0;n<1800&&!game.events.ready;++n)game.events.Step(1.f/60,map.walker.feet);
        CHECK(game.events.ready);
        game.Step(.016f,map.walker.feet,{0,0,1},false,false,map.faces);
        capture.Render();
        fs::path path(entry.path);
        auto name=path.parent_path().filename().string()+"-"+path.stem().string()+".bmp";
        std::vector<uint8_t> normal;
        if(capture.Save(output/name,&normal))++rendered;
        else std::fprintf(stderr,"Constant RGB for %s\n",entry.path);
        auto& events=game.events;
        if(entry.may||path.stem()=="2-01"||events.ThermalAvailable()){
            auto saved=events;
            if(entry.may)CHECK(events.CrewAction(47,0));
            else if(path.stem()=="2-01")CHECK(events.CrewAction(528,0));
            CHECK(events.ThermalAvailable()&&!events.ThermalActive());
            events.thermal=true;
            events.visor=1;
            CHECK(events.ThermalActive());
            std::vector<uint8_t> goggles,second;
            const auto label=entry.may?"may-thermal.bmp":"thermal-"+name;
            capture.Render();CHECK(capture.Save(output/label,&goggles)&&goggles!=normal);
            // A transparent layer, spark or muzzle drawn after the CLUT
            // would leak ordinary RGB. Check every output pixel.
            for(size_t i=0;i<goggles.size();i+=4){
                const auto b=goggles[i],g=goggles[i+1],r=goggles[i+2];
                CHECK(goggles[i+3]==255&&r>=5&&(g<=10||r>=100)&&(g<160||r==255)&&
                      (r>=100||g<=10)&&(r<140||r==255||b<=10));
            }
            capture.Render();CHECK(capture.Save(output/("repeat-"+label),&second)&&second==goggles);
            events=std::move(saved);
            capture.Render();CHECK(capture.Save(output/("restore-"+name),&second)&&second==normal);
            std::puts("PASS thermal palette, repeated toggle frame and exact normal restore");
        }
        if(entry.may){
            // Compare each layer with its own disabled frame, keeping the clock fixed.
            const auto feet=map.walker.feet;
            const float yaw=map.yaw,pitch=map.pitch;
            std::vector<uint8_t> on,off;
            auto layer=[&](const char* label,unsigned pass,float x,float z,float a,float b){
                map.walker.feet={x,0,z};map.yaw=a;map.pitch=b;
                capture.Render();CHECK(capture.Save(output/(std::string(label)+".bmp"),&on));
                auto& count=capture.frame->count[pass];
                const unsigned saved=count;CHECK(saved);
                count=0;
                capture.Render();CHECK(capture.Save(output/(std::string(label)+"-off.bmp"),&off));
                count=saved;
            };
            auto changed=[&](unsigned x,unsigned y,unsigned w,unsigned h,int sign){
                unsigned n=0;
                for(unsigned v=y;v<y+h;++v)for(unsigned u=x;u<x+w;++u){
                    const size_t p=(v*width+u)*4;
                    int delta=0;
                    for(int c=0;c<3;++c)delta+=int(on[p+c])-int(off[p+c]);
                    CHECK(delta*sign>=0);
                    n+=delta!=0;
                }
                return n;
            };
            layer("may-door",1,310,-418,1.25f,-.54f);
            const auto light=changed(215,229,447,217,1);
            CHECK(light>24000&&light<42000);
            layer("may-scorch",2,1640,4230,1.25f,-.35f);
            CHECK(changed(198,136,553,147,-1)>65000);
            // Slight camera motion used to drop whole strips of projected light.
            for(int step:{-1,0,1}){
                layer(step<0?"may-alley-left":step?"may-alley-right":"may-alley",4,
                      1720+step*.3f,2490+step*.6f,.05f+step*.0004f,-.18f-step*.0001f);
                const auto road=changed(312,230,70,51,1)+changed(457,230,50,45,1);
                CHECK(road>3600&&road<3800);
                CHECK(changed(520,185,8,47,1)==0); // Pole still occludes the light.
            }
            map.walker.feet=feet;map.yaw=yaw;map.pitch=pitch;
            capture.Render();CHECK(capture.Save(output/"may-layers-restore.bmp",&off)&&off==normal);
            std::puts("PASS May door, scorch, moving alley lighting, pole occlusion and exact restore");
        }
        if(entry.may&&!game.events.lamps.empty()){
            auto& lamp=game.events.lamps.front();
            auto eye=game.events.entities[lamp.source.id].position;
            const roll_call::Vec right{1,0,0},up{0,1,0},forward{0,0,1};
            auto lights=roll_call::SceneLights(game,eye,right,up,forward);
            CHECK(lights[3]>0&&lights[7]>0);
            auto original=game.events.shakes;
            game.events.shakes={{lamp.source.id,{1,0,0,100,.5f,.5f}}};
            CHECK(roll_call::Length(roll_call::CameraMotion(game.events,eye+right*101,right,up))==0);
            CHECK(roll_call::Length(roll_call::CameraMotion(game.events,eye,right,up))>.0001f);
            game.events.shakes=std::move(original);
        }
        if(entry.kind==roll_call::Kind::Test&&!entry.may){
            std::vector<uint8_t> before,after;
            CHECK(capture.Save(output/"throw-start.bmp",&before));
            // Freeze the camera and clock. Remove the fitting so its point
            // light cannot make a missing static projection pass look correct.
            CHECK(map.sceneryLights&&map.actorLights&&!game.player.flash);
            const auto fov=map.fov,weaponFov=map.weaponFov;
            auto lamps=std::move(game.events.lamps);
            game.events.lamps.clear();
            std::vector<uint8_t> projected;
            capture.Render();CHECK(capture.Save(output/"range-projected.bmp",&projected));
            auto compare=[&](const char* label){
                capture.Render();CHECK(capture.Save(output/(std::string(label)+".bmp"),&after));
                unsigned changed=0;
                for(size_t i=0;i<projected.size();i+=4)
                    if(std::memcmp(projected.data()+i,after.data()+i,3))++changed;
                std::printf("  %s changed %u RGB pixels\n",label,changed);
                CHECK(changed>0);
            };
            map.sceneryLights=false;
            compare("range-unlit");
            map.sceneryLights=true;
            map.fov=80;
            compare("range-world-fov");
            map.fov=fov;map.weaponFov=150;
            compare("range-weapon-fov");
            map.weaponFov=weaponFov;
            // A fixed muzzle flash lights the view model even at an unlit spawn.
            game.player.flash=1;
            map.sceneryLights=false;
            capture.Render();CHECK(capture.Save(output/"range-actor-lit.bmp",&projected));
            map.actorLights=false;
            compare("range-actor-unlit");
            game.player.flash=0;map.actorLights=map.sceneryLights=true;
            game.events.lamps=std::move(lamps);
            capture.Render();CHECK(capture.Save(output/"range-restored.bmp",&after)&&before==after);
            std::puts("PASS range projections, actor lighting, world and weapon FOV, exact restore");
            for(unsigned id=10;id<=13;++id){
                const auto& mesh=map.equipment[id];
                CHECK(mesh.projectile&&mesh.projectile<mesh.indices.size());
                roll_call::Vec dir{std::sin(map.yaw)*std::cos(map.pitch),std::sin(map.pitch),std::cos(map.yaw)*std::cos(map.pitch)};
                game.throws.push_back({map.walker.feet+roll_call::Vec{0,game.eyeHeight,0}+dir*125,{},1,0,id});
                capture.Render();CHECK(capture.Save(output/("throw-"+std::to_string(id)+".bmp"),&after)&&before!=after);
                game.throws.clear();
            }
            // Compare the two motion lanes with the camera and all other
            // actors fixed. A retired model cannot show the final collapse.
            const auto feet=map.walker.feet;
            const float yaw=map.yaw,pitch=map.pitch;
            auto& prop=game.actors.at(9);
            map.walker.feet=prop.origin+roll_call::Vec{0,0,365};
            map.yaw=3.14159265f;map.pitch=-.24f;
            capture.Render();CHECK(capture.Save(output/"rubble-idle.bmp",&before));
            prop.motion=1;prop.stride=1;
            capture.Render();CHECK(capture.Save(output/"rubble-hit.bmp",&after)&&before!=after);
            CHECK(game.events.Remove(9));prop.motion=4;
            capture.Render();CHECK(capture.Save(output/"rubble-falling.bmp",&before));
            prop.stride=3;
            capture.Render();CHECK(capture.Save(output/"rubble-down.bmp",&after)&&before!=after);
            map.Spawn(0);
            map.walker.feet=feet;map.yaw=yaw;map.pitch=pitch;
            for(int n=0;n<1800&&!game.events.ready;++n)game.events.Step(1.f/60,feet);
            CHECK(game.events.ready&&game.events.Active(9));
            game.Step(.016f,feet,{0,0,1},false,false,map.faces);
            CHECK(game.actors[15].alive);
            std::puts("PASS range rubble motion and final pose");
        }
        if(!game.events.emitters.empty()&&(entry.may||path.stem()=="1-01")){
            std::vector<uint8_t> base,effect;
            CHECK(capture.Save(output/("before-"+name),&base));
            const float pitch=map.pitch;
            roll_call::Vec aim{std::sin(map.yaw)*std::cos(pitch),std::sin(pitch),std::cos(map.yaw)*std::cos(pitch)};
            CHECK(!game.events.surfaces.empty());
            for(unsigned material:{1u,2u,3u,5u}){
                game.SurfaceImpact(map.walker.feet+roll_call::Vec{0,game.eyeHeight,0}+aim*165,{material,aim*(-1)});
                CHECK(!game.bursts.empty());
                for(auto& burst:game.bursts)burst.age=.035f;
                capture.Render();
                CHECK(capture.Save(output/("impact-"+std::to_string(material)+"-"+name),&effect)&&base!=effect);
                game.bursts.clear();
            }
            game.BurstAt(map.walker.feet+roll_call::Vec{0,game.eyeHeight,0}+aim*300,-1);
            game.bursts.back().age=.25f;
            capture.Render();
            CHECK(capture.Save(output/("blast-"+name),&effect)&&base!=effect);
            game.bursts.clear();
            for(int i=0;i<450;++i)game.events.Step(1.f/60,map.walker.feet);
            capture.Render();CHECK(capture.Save(output/("weather-"+name),&effect));
            auto fx=std::move(game.events.emitters);
            capture.Render();CHECK(capture.Save(output/("still-"+name),&base));
            CHECK(base!=effect);
            game.events.emitters=std::move(fx);
        }
        if(game.lift.face){
            auto& cab=game.actors[game.lift.cab];
            CHECK(game.events.Active(game.lift.cab));
            map.walker.feet=cab.origin+roll_call::Vec{-450,0,0};
            map.yaw=1.5707963f;map.pitch=-.12f;
            capture.Render();CHECK(capture.Save(output/"lift-open.bmp"));
            cab.motion=cab.stride=1;
            capture.Render();CHECK(capture.Save(output/"lift-closed.bmp"));
        }
        if(entry.may||entry.kind==roll_call::Kind::Test){
            game.player.shield=true;
            capture.Render();CHECK(capture.Save(output/(entry.may?"may-shield.bmp":"oct-shield.bmp")));
            game.player.shield=false;
            auto gear=output/"equipment";fs::create_directories(gear);
            unsigned extra=0;
            for(unsigned i=2;i<map.equipment.size();++i){
                if(map.equipment[i].indices.empty())continue;
                CHECK(game.player.Equip(i));++extra;
                capture.Render();CHECK(capture.Save(gear/((entry.may?"may-":"oct-")+std::to_string(i)+".bmp")));
            }
            CHECK(extra==(entry.may?2:10));
            CHECK(game.player.Equip(1));
            {
                // Freeze world time, flash and procedural kick to isolate authored movement.
                const auto original=game.player;
                for(unsigned id:{1u,2u,3u,4u,5u}){
                    if(entry.may&&(id==2||id==5))continue;
                    auto& p=game.player;
                    p.Reset(entry.may);
                    CHECK(p.Equip(id));
                    auto& mesh=id==1?map.pistol:map.equipment[id];
                    const auto& clips=mesh.weaponClips;
                    const float mayFire[]={0,.36f,0,.4f,.4f};
                    const float octFire[]={0,.32f,.358333f,.4f,.475f,.6f};
                    const float octReload[]={0,2.6f,3.f,2.275f,1.716667f,1.916667f};
                    CHECK(!clips[0].times.empty()&&!clips[1].times.empty());
                    CHECK(mesh.muzzles.size()==clips[0].times.size()&&mesh.muzzles[0].z>3);
                    CHECK(std::abs(clips[0].times.back()-(entry.may?mayFire[id]:octFire[id]))<.0001f);
                    CHECK(std::abs(clips[1].times.back()-(entry.may?.4f:octReload[id]))<.0001f);
                    if(entry.may)CHECK(!clips[2].times.empty()&&std::abs(clips[2].times.back()-(id==4?.6f:.4f))<.0001f);
                    else CHECK(clips[2].times.empty());
                    std::vector<uint8_t> idle,shot,lower,down,raise,rest;
                    auto pose=[&](const char* phase,std::vector<uint8_t>& pixels){
                        capture.Render();
                        CHECK(capture.Save(gear/((entry.may?"may-":"oct-")+std::to_string(id)+"-"+phase+".bmp"),&pixels));
                    };
                    pose("idle",idle);
                    if(id==roll_call::Player::Taser){
                        // Compare the weapon alone, without any HUD or camera changes.
                        std::vector<std::vector<uint8_t>> counters{idle};
                        for(unsigned n=0;n<5;++n){
                            p.ammo=n;
                            pose(("lcd-"+std::to_string(n)).c_str(),rest);
                            for(const auto& other:counters)CHECK(other!=rest);
                            counters.push_back(rest);
                        }
                        p.ammo=p.capacity;
                        const float clock=game.flameClock;
                        game.flameClock=0;pose("charge-empty",shot);
                        game.flameClock=.5f;pose("charge-full",rest);
                        CHECK(shot!=rest);
                        game.flameClock=1;pose("charge-wrap",rest);
                        CHECK(shot==rest);
                        game.flameClock=clock;
                        std::puts("PASS taser counters 00 through 05, charge cycle and wrap");
                    }
                    roll_call::PlayerInput input{};
                    input.fire=true;
                    CHECK(p.Tick(1.f/60,input));
                    const bool scenery=map.sceneryLights,actors=map.actorLights;
                    map.sceneryLights=map.actorLights=false;
                    p.fireAge=.018f;
                    pose("flash",shot);
                    p.flash=0;
                    pose("no-flash",rest);
                    CHECK(shot!=rest);
                    p.fireAge=0;
                    map.sceneryLights=scenery;map.actorLights=actors;
                    p.flash=p.recoil=0;
                    for(int n=1;n<=40;++n){
                        p.Tick(1.f/60,{});
                        if(n==6)pose("shot",shot);
                    }
                    pose("after-shot",rest);
                    CHECK(shot!=idle&&p.ammo+1==p.capacity);
                    if(id==roll_call::Player::Taser){
                        CHECK(rest!=idle);
                        ++p.ammo;pose("same-ammo",rest);--p.ammo;
                    }
                    CHECK(rest==idle);
                    input.fire=false;input.reload=true;
                    p.Tick(1.f/60,input);
                    CHECK(p.reloading);
                    const int duration=entry.may?(id==4?72:108):int(std::lround(octReload[id]*60));
                    for(int n=1;n<=duration+1;++n){
                        p.Tick(1.f/60,{});
                        if(n==(entry.may?12:duration/5))pose("lower",lower);
                        if(n==(entry.may?27:duration/2))pose("down",down);
                        if(n==(entry.may?(id==4?54:96):duration*4/5))pose("raise",raise);
                    }
                    pose("rest",rest);
                    CHECK(!p.reloading&&p.ammo==p.capacity&&idle==rest);
                    CHECK(shot!=down&&idle!=lower&&lower!=down&&idle!=down&&down!=raise&&raise!=rest);
                    std::printf("PASS %s gun %u shot, reload phases and exact idle restoration\n",entry.may?"May":"October",id);
                }
                game.player=original;
            }
            if(entry.may){
                auto step=[&](roll_call::Vec p){
                    game.events.Step(1.f/60,p);
                    for(auto i:game.people)
                        if(game.events.Active(i)&&game.events.entities[i].hostile)game.events.Remove(i);
                    game.SyncDoors(map.faces,map.walker);
                    game.Step(1.f/60,p,{0,0,1},false,false,map.faces);
                };
                step({960,0,-360});step({1640,0,2825});
                for(int n=0;n<5400&&!game.actors.at(348).spraying;++n)step({2810,0,4500});
                CHECK(game.actors.at(348).spraying);
                map.walker.feet={4640,0,5490};
                map.yaw=.87f;map.pitch=-.12f;
                capture.Render();CHECK(capture.Save(output/"may-hose.bmp"));
                for(int n=0;n<330;++n)step({2810,0,4500});
                CHECK(!game.events.Active(447));
                capture.Render();CHECK(capture.Save(output/"may-cooled.bmp"));
                game.events.outcome=roll_call::Events::Outcome::Complete;
                CHECK(map.cine.Ending(6.5f,game.events));
                std::vector<uint8_t> ending,unarmed;
                capture.Render();CHECK(capture.Save(output/"may-ending.bmp",&ending));
                game.player.shield=true;
                capture.Render();CHECK(capture.Save(output/"may-ending-shield.bmp",&unarmed)&&ending==unarmed);
                game.player.shield=false;
            }
            if(!entry.may){
                auto& actor=game.events.entities[15];
                CHECK(game.events.Active(15));
                map.yaw=std::atan2(actor.position.x-map.walker.feet.x,actor.position.z-map.walker.feet.z);
                map.pitch=-.13f;
                // Freeze both camera and clock. Actor 15 in 0-99 shares a
                // Banger skin with actor 3 but has the Blazer throw behaviour.
                auto& body=game.actors[15];
                body.motion=0;body.action=0;body.brain.clear=false;
                std::vector<uint8_t> idle,ready,release;
                capture.Render();CHECK(capture.Save(output/"oct-character.bmp",&idle));
                if(!map.people.poses.empty()){
                    CHECK(map.people.motion.size()==map.people.vertices.size()*16*(4+map.people.hitRates.size()));
                    auto row=std::find_if(map.people.ranges.begin(),map.people.ranges.end(),
                                          [](const auto& r){return r.actor==15;});
                    CHECK(row!=map.people.ranges.end());
                    auto& pose=map.people.poses.at(row-map.people.ranges.begin());
                    CHECK(pose.special==5&&pose.idle>0&&pose.loop>0&&pose.attack>0);
                    body.brain.clear=true;
                    capture.Render();CHECK(capture.Save(gear/"molotov-ready.bmp",&ready));
                    body.action=4;body.sinceAction=(1.f/3)/pose.attack;
                    capture.Render();CHECK(capture.Save(gear/"molotov-throw.bmp",&release));
                    CHECK(idle!=ready&&ready!=release&&idle!=release);
                    body.action=0;body.brain.clear=false;
                    if(!map.people.hitRates.empty()){
                        std::vector<uint8_t> hit;
                        body.hitLane=4;body.hitTime=.125f/map.people.hitRates[0];
                        capture.Render();CHECK(capture.Save(gear/"hit-chest.bmp",&hit));
                        CHECK(hit!=idle);
                        body.hitLane=0;body.hitTime=0;
                    }
                }
                CHECK(!map.people.motion.empty());
                body.motion=1;
                for(unsigned i=0;i<4;++i){
                    body.stride=float(i);
                    capture.Render();CHECK(capture.Save(gear/("walk-"+std::to_string(i)+".bmp")));
                }
            }
        }
        // Stage a shot in front of the spawn for repeatable GPU inspection.
        // Real mission input and event progression are tested separately.
        if(entry.may||entry.kind==roll_call::Kind::Test||!std::strcmp(entry.label,"2-01")){
            using namespace roll_call;
            CHECK(Open(entry));
            auto& m=*active;
            auto& g=m.game;
            auto& d=g.deaths;
            const bool bottle=entry.kind==Kind::Test;
            if(m.cine.active)CHECK(!m.cine.Step(0,g.events,true));
            auto save=[&](const std::string& label,std::vector<uint8_t>* dst=nullptr){
                capture.Render();
                CHECK(capture.Save(output/((entry.may?"may-":bottle?"oct-":"oct-gun-")+label+".bmp"),dst));
            };
            // In October 2-01 face along the road. The original heading
            // lands this target across a kerb that rejects pool placement.
            if(!entry.may&&!bottle)m.yaw-=.8f;
            Vec aim{std::sin(m.yaw),0,std::cos(m.yaw)};
            Vec pos=m.walker.feet+aim*270;
            pos.y+=120;
            pos.y-=Trace(pos,{0,-1,0},300,m.faces);
            const auto eye=m.walker.feet+Vec{0,170,0};
            m.pitch=-.27f;
            unsigned who=0;
            for(int n=0;n<1800&&!who;++n){
                g.events.Step(1.f/60,m.walker.feet);
                if(!g.events.ready)continue;
                g.SyncDoors(m.faces,m.walker);
                g.Step(1.f/60,m.walker.feet,aim,false,false,m.faces);
                for(auto i:g.people)if(g.events.Active(i)&&
                   g.actors[i].alive&&(entry.may?g.events.entities[i].role=="BurnersBruteBehaviour":i==(bottle?15u:73u))){
                    who=i;break;
                }
            }
            CHECK(who);
            CHECK(who<d.binding.size()&&d.binding[who]>=0);
            auto& opponent=g.actors[who];
            CHECK(opponent.alive&&g.events.entities[who].hostile);
            // October 2-01 also has a teammate directly in the line of fire.
            // Move the other actors out of this fixed-camera shot fixture.
            for(auto i:g.people)if(i!=who)g.events.entities[i].position=m.walker.feet-aim*350;
            d.Reset();
            g.events.entities[who].position=pos;
            opponent.yaw=m.yaw+3.14159265f;
            save("armed");
            const unsigned rounds=g.player.ammo;
            for(int n=0;n<120&&opponent.alive;++n){
                PlayerInput input{};
                input.fire=n%12==0;
                if(g.player.Tick(1.f/60,input))CHECK(g.Shot(eye,aim,m.faces)==HitFlesh);
            }
            CHECK(!opponent.alive&&!g.events.Active(who)&&rounds>g.player.ammo);
            CHECK(d.bodies.size()==1&&d.bodies.front().actor==who&&d.bodies.front().physics);
            CHECK(d.drops.size()==1&&!d.drops.front().landed);
            std::printf("%s actor %u killed in %u shots\n",entry.path,who,rounds-g.player.ammo);
            for(int n=0;n<30;++n)g.player.Tick(1.f/60,{});
            auto step=[&](int n){while(n-->0)d.Step(1.f/60,eye,aim,m.faces);};
            step(18);
            CHECK(d.drops.size()==1&&!d.drops.front().landed&&d.drops.front().current.pivot.y<d.drops.front().initial.pivot.y);
            std::vector<uint8_t> falling,hidden;
            save("fall",&falling);
            auto moving=d.drops.front();
            d.drops.clear();save("without-fall",&hidden);
            CHECK(falling!=hidden);
            d.drops.push_back(moving);
            step(360);
            CHECK(d.bodies.size()==1);
            auto& b=d.bodies[0];
            std::printf("%s landing: age=%.2f y=%.2f spread=%.3f support=%.2f\n",
                         entry.path,b.age,b.p[0].y-pos.y,b.spread,b.extent);
            m.pitch=-.47f;
            std::vector<uint8_t> withPool,without;
            save("rest",&withPool);
            CHECK(b.sleeping&&b.spread>0);
            if(bottle){
                CHECK(d.drops.empty()&&g.fires.empty());
                std::puts("PASS unlit bottle fell and retired");
            }else{
                CHECK(d.drops.size()==1&&d.drops.front().landed);
                auto dropped=d.drops.front();
                d.drops.clear();save("without-item",&without);
                CHECK(withPool!=without);
                std::printf("%s weapon %u released at %.2f cm, rested %.2f cm above support, visible pixels verified\n",
                            entry.path,d.meshes[dropped.mesh].weapons[dropped.part].kind,dropped.distance,
                            dropped.current.pivot.y-dropped.initial.pivot.y+dropped.distance);
                d.drops.push_back(dropped);
            }
            b.spread=0;save("dry",&without);
            CHECK(withPool!=without);
            d.Reset();d.Spawn(who,pos,opponent.yaw,{},false);step(52);save("die");
            step(150);save("die-rest");
            CHECK(d.bodies.size()==1&&!d.bodies[0].physics);
        }
    }
    CHECK(rendered==maps.size());
    std::printf("PASS %u Roll Call maps at %ux%u\n",rendered,width,height);
    return 0;
}
