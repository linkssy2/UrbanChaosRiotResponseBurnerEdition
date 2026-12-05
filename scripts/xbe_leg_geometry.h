#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

// Owner-view triangle filtering. Preserve the source skin, winding and pose;
// never collapse bones or modify the shared character's vertex/index storage.
namespace trial_legs {
inline uint32_t Word(const uint8_t* p){uint32_t v;std::memcpy(&v,p,4);return v;}
inline uint16_t Half(const uint8_t* p){uint16_t v;std::memcpy(&v,p,2);return v;}
inline bool Triangles(const uint8_t* p,size_t size,unsigned vertices,std::vector<uint16_t>& out){
    if(!p||size<24||size>1024*1024||(size&3)||Word(p)!=0x417fc)return false;
    const unsigned primitive=Word(p+4);if(primitive!=5&&primitive!=6)return false;
    std::vector<uint16_t> input;size_t at=8;bool odd=false,ended=false;
    while(at<size-4){
        const uint32_t h=Word(p+at);at+=4;
        if((h&0xe003ffffu)==0x40001800u&&!odd){
            const unsigned n=(h>>18)&2047;if(!n||n>(size-4-at)/4)return false;
            for(unsigned i=0;i<n*2;++i){unsigned v=Half(p+at+i*2);if(v>=vertices)return false;input.push_back(uint16_t(v));}at+=n*4;
        }else if(h==0x41808&&!odd&&!input.empty()){
            if(size-4-at<4)return false;const unsigned v=Word(p+at);at+=4;
            if(v>=vertices||v>65535)return false;input.push_back(uint16_t(v));odd=true;
        }else if(h==0x417fc&&!input.empty()){
            if(size-4-at<4||Word(p+at))return false;at+=4;ended=true;break;
        }else return false;
    }
    if(!ended||input.size()<3||(primitive==5&&input.size()%3))return false;
    const size_t padding=input.size()<316?158-(input.size()+1)/2:0;
    if(padding){
        if(at>=size-4)return false;const unsigned h=Word(p+at);at+=4;
        if((h&0xe003ffffu)!=0x40000100u||((h>>18)&2047)!=padding||padding!=(size-4-at)/4)return false;
        for(size_t i=0;i<padding;++i,at+=4)if(Word(p+at))return false;
    }
    if(at!=size-4)return false;
    if(primitive==5)out=std::move(input);
    else{out.clear();for(size_t i=2;i<input.size();++i){const unsigned flip=unsigned(i&1);out.push_back(input[i-2+flip]);out.push_back(input[i-1-flip]);out.push_back(input[i]);}}
    return true;
}
inline std::vector<uint32_t> Packet(const std::vector<uint16_t>& triangles){
    // Empty material batches still execute their palette updates. Submit one
    // degenerate triangle so the original command path has a valid packet.
    const std::vector<uint16_t> empty{0,0,0};const auto& indices=triangles.empty()?empty:triangles;
    std::vector<uint32_t> out{0x417fc,5};size_t at=0;
    while(at+1<indices.size()){
        const unsigned n=unsigned(std::min<size_t>(2047,(indices.size()-at)/2));out.push_back(0x40001800u|(n<<18));
        for(unsigned i=0;i<n;++i,at+=2)out.push_back(indices[at]|uint32_t(indices[at+1])<<16);
    }
    if(at<indices.size()){out.push_back(0x41808);out.push_back(indices[at]);}
    out.push_back(0x417fc);out.push_back(0);
    const size_t padding=indices.size()<316?158-(indices.size()+1)/2:0;
    if(padding){out.push_back(0x40000100u|(uint32_t(padding)<<18));out.insert(out.end(),padding,0);}
    out.push_back(0);return out;
}
inline bool HiddenVertex(const uint8_t* skin,const std::array<int,192>& palette,
                         const std::vector<bool>& hidden,bool& result){
    const int weights[]={skin[6],skin[7],255-int(skin[6])-int(skin[7])};
    if(weights[2]<0)return false;unsigned hidden_weight=0;
    for(unsigned i=0;i<3;++i)if(weights[i]){
        int16_t offset;std::memcpy(&offset,skin+i*2,2);const int row=96+offset;
        if(row<0||row>=192||palette[row]<0||size_t(palette[row])>=hidden.size())return false;
        if(hidden[palette[row]])hidden_weight+=unsigned(weights[i]);
    }
    // Preserve lower-body transition vertices with a minor upper-body influence.
    result=hidden_weight*2>=255;
    return true;
}
}
