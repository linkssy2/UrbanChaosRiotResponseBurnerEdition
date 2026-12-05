#pragma once
#include "xbe_leg_geometry.h"
#include "kernel/memory.h"
#include "xbe_input_memory.h"

// A private resource facade shares immutable skin/material/animation data and
// replaces only draw packets. Its caller scopes resource+68 to the owner view.
// Original full-body resources remain available to the other split-screen view.
struct TrialLegMesh {
    uint32_t allocation=0,source=0,resource=0,source_batches=0,private_batches=0,batch_count=0;
    bool attempted=false;
    void Reset(){if(allocation)mem::FreeContiguous(allocation);allocation=source=resource=source_batches=private_batches=batch_count=0;attempted=false;}
    bool Prepare(uint8_t* b,uint32_t original){
        using namespace trial_legs;
        if(source!=original){Reset();source=original;}
        if(attempted){
            if(resource&&TrialGuestReadable(source_batches,batch_count*33)&&TrialGuestReadable(private_batches,batch_count*33)){
                // Material/light membership flags are refreshed by the original
                // renderer. Keep those current without touching private packets.
                for(unsigned i=0;i<batch_count;++i)std::memcpy(b+private_batches+i*33,b+source_batches+i*33,9);
                return true;
            }
            return false;
        }
        attempted=true;
        const auto span=[](uint32_t p,uint32_t n){return p&&TrialGuestReadable(p,n);};
        const auto word=[&](uint32_t p){return Word(b+p);};
        if(!span(original,0x4c)||word(original)!=0x457008)return false;
        const unsigned count=word(original+12);const uint32_t meta=word(original+0x40),groups=word(original+0x38);
        if(!count||count>121||word(original+8)!=1||!span(meta,count*160)||!span(groups,0x38)||word(groups)!=1)return false;
        std::vector<bool> hidden(count);unsigned head=0,left=0,right=0;
        for(unsigned i=0;i<count;++i){
            const uint8_t* m=b+meta+i*160;const unsigned parent=Half(m+22);
            if((i&&parent>=i)||(!i&&parent))return false;
            const bool h=!std::memcmp(m+4,"Bip01 Head\0",11);
            const bool l=!std::memcmp(m+4,"Bip01 L UpperArm",16);
            const bool r=!std::memcmp(m+4,"Bip01 R UpperArm",16);
            const bool upper=h||l||r;head+=h;left+=l;right+=r;
            hidden[i]=upper||(i&&hidden[parent]);
        }
        // Keep the original torso surface intact: spine-based filtering leaves
        // visible open boundaries above the hips. Only head/arms are excluded;
        // the render-only setback keeps the chest behind the eye.
        if(head!=1||left!=1||right!=1)return false;
        const uint32_t node=word(groups+0x34);if(!span(node,0x70))return false;
        const unsigned vertices=word(node+8),draws=word(node+12);
        const uint32_t batches=word(node+0x24),updates=word(node+0x38),skin=word(node+0x3c);
        if(!vertices||vertices>65536||!draws||draws>512||!span(batches,draws*33)||!span(updates,draws*8)||!span(skin,12))return false;
        // Vertex-buffer Data is a physical address, unlike recorded pushbuffer
        // Data (a guest virtual address). Match gpu/vertex.cpp's translation.
        const uint32_t skin_data=mem::VirtualFromPhysical(word(skin+4));
        if(!span(skin_data,vertices*8))return false;
        std::array<int,192> palette;palette.fill(-1);
        std::vector<std::vector<uint32_t>> packets;size_t bytes=0x4c+0x38+0x70+draws*33;bytes=(bytes+15)&~size_t(15);
        size_t kept=0,removed=0;
        for(unsigned draw=0;draw<draws;++draw){
            const unsigned changes=word(updates+draw*8);const uint32_t list=word(updates+draw*8+4);
            if(changes>192||(changes&&!span(list,changes*4)))return false;
            for(unsigned i=0;i<changes;++i){
                const unsigned bone=Half(b+list+i*4);const int row=96+int(int8_t(b[list+i*4+2]));
                if(bone>=count||row<0||row>189)return false;palette[row]=int(bone);
            }
            const uint32_t batch=batches+draw*33,pb=word(batch+13),size=word(batch+21);
            std::vector<uint16_t> triangles,filtered;
            if(!size||size>1024*1024||!span(pb,size)||!Triangles(b+pb,size,vertices,triangles))return false;
            for(size_t i=0;i<triangles.size();i+=3){
                bool hide=false;
                for(unsigned corner=0;corner<3;++corner){bool value=false;if(!HiddenVertex(b+skin_data+triangles[i+corner]*8,palette,hidden,value))return false;hide|=value;}
                if(hide){++removed;continue;}++kept;filtered.insert(filtered.end(),triangles.begin()+i,triangles.begin()+i+3);
            }
            packets.push_back(Packet(filtered));bytes+=packets.back().size()*4;
            if(bytes>2*1024*1024)return false;
        }
        if(!kept||!removed)return false;
        allocation=mem::AllocContiguous(uint32_t(bytes),0,0xffffffffu,16);if(!allocation)return false;
        if(!span(allocation,uint32_t(bytes))){Reset();attempted=true;source=original;return false;}
        resource=allocation;const uint32_t group_copy=resource+0x4c,node_copy=group_copy+0x38,batch_copy=node_copy+0x70;
        const auto put=[&](uint32_t p,uint32_t v){std::memcpy(b+p,&v,4);};
        std::memcpy(b+resource,b+original,0x4c);std::memcpy(b+group_copy,b+groups,0x38);std::memcpy(b+node_copy,b+node,0x70);std::memcpy(b+batch_copy,b+batches,draws*33);
        put(resource+0x38,group_copy);put(group_copy+0x34,node_copy);put(node_copy+0x24,batch_copy);
        source_batches=batches;private_batches=batch_copy;batch_count=draws;
        uint32_t cursor=(batch_copy+draws*33+15)&~15u;
        for(unsigned i=0;i<draws;++i){
            const auto& packet=packets[i];const uint32_t size=uint32_t(packet.size()*4);
            std::memcpy(b+cursor,packet.data(),size);
            put(batch_copy+i*33+13,cursor);
            put(batch_copy+i*33+21,size);cursor+=size;
        }
        return true;
    }
};
