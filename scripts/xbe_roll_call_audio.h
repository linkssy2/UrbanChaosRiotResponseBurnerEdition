#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <stdexcept>
#include "xbe_roll_call.h"
#pragma comment(lib, "bcrypt.lib")

namespace roll_call::music {
namespace detail {
// The sole supported WAV is the October bank's stereo 16-bit title loop.
// Validate it on the menu thread, then publish immutable PCM to the mixer.
inline constexpr unsigned frames=479985, header=44;
inline std::array<int16_t,frames*2> pcm{};
inline bool Verified(const std::filesystem::path& path,unsigned bytes,const char (&expected)[65],
                     std::vector<unsigned char>& data){
    if(!Regular(path))return false;
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(file.tellg()!=std::streamoff(bytes))return false;
    data.resize(bytes);
    if(!file.seekg(0).read(reinterpret_cast<char*>(data.data()),bytes))return false;
    BCRYPT_ALG_HANDLE algorithm=nullptr;
    if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return false;
    std::array<unsigned char,32> hash{};
    NTSTATUS status=BCryptHash(algorithm,nullptr,0,data.data(),bytes,hash.data(),ULONG(hash.size()));
    BCryptCloseAlgorithmProvider(algorithm,0);
    if(status<0)return false;
    constexpr char digits[]="0123456789abcdef";
    for(size_t i=0;i<hash.size();++i)
        if(expected[2*i]!=digits[hash[i]>>4]||expected[2*i+1]!=digits[hash[i]&15])return false;
    return true;
}
inline bool Load(const std::filesystem::path& path){
    std::vector<unsigned char> wav;
    if(!Verified(path,header+sizeof(pcm),
        "5df5213db5e6762ee111e43274e68161290ca4422d07cdc0f6e04ca4d8fc79c1",wav))return false;
    static bool loaded=false;
    if(!loaded){std::memcpy(pcm.data(),wav.data()+header,sizeof(pcm));loaded=true;}
    return true;
}

// The presentation thread builds each immutable bank once. No filesystem,
// locking, allocation or object destruction runs on the output thread.
struct Clip { unsigned rate=0,count=0;const int16_t* samples=nullptr; };
using Bank=std::array<Clip,9>;
inline Bank mayBank{},octoberBank{};
inline std::array<int16_t,129998/2> mayPcm{};
inline std::array<int16_t,640554/2> octoberPcm{};
inline const Bank* pending=nullptr;
inline bool LoadBank(const std::filesystem::path& path){
    std::vector<unsigned char> bytes;
    Bank* bank=nullptr;
    if(Verified(path,sizeof(mayPcm),"a0e6a3a1e70562c5b0ebe6ce5612f8be5dc84309fc01304cb0bfc46927b260cd",bytes))
        bank=&mayBank;
    else if(Verified(path,sizeof(octoberPcm),"422948587139133cf0eca8c01e5d78589c14c06c10d4d167be33de75a986771c",bytes))
        bank=&octoberBank;
    else return false;
    if(!(*bank)[1].rate){
        if(std::memcmp(bytes.data(),"RCPCM001",8))return false;
        auto storage=bank==&mayBank?mayPcm.data():octoberPcm.data();
        Bank decoded{};
        for(size_t pos=8;pos<bytes.size();){
            uint32_t record[3];
            if(bytes.size()-pos<sizeof(record))return false;
            std::memcpy(record,bytes.data()+pos,sizeof(record));pos+=sizeof(record);
            auto [id,rate,count]=record;
            if(!id||id>=decoded.size()||decoded[id].rate||!rate||rate>48000||
               !count||count>(bytes.size()-pos)/2)return false;
            decoded[id]={rate,count,storage+pos/2};
            pos+=count*2;
        }
        if(!decoded[1].rate)return false;
        std::memcpy(storage,bytes.data(),bytes.size());
        *bank=decoded;
    }
    pending=bank;
    return true;
}

enum : unsigned { owned=1, track=2, exploring=4, effects=8, weaponMask=0xf0,
                  opening=0x100, bankUnit=0x200, bankMask=0xe00, frozen=0x1000,
                  nextMap=0x2000, epoch=0x200000 };
// Each verified level is published once. The audio thread reads its immutable
// planar ADPCM in place; no runtime disc access or whole-level PCM expansion.
struct Sample {
    unsigned rate,frames,channels;
    const unsigned char* bytes;
};
struct Layer { unsigned sample,delay,loop,upper=0; };
struct Event {
    unsigned id=0,lane=0;
    std::vector<Layer> layers;
};
struct Mission {
    std::vector<unsigned char> bytes;
    std::vector<Sample> sounds;
    std::vector<Event> cues;
    bool Decode(size_t pos){
        auto get=[&](){
            if(bytes.size()-pos<4)throw std::runtime_error("Truncated mission audio");
            uint32_t n;std::memcpy(&n,bytes.data()+pos,4);pos+=4;
            return n;
        };
        if(pos>bytes.size()||bytes.size()-pos<16)return false;
        const bool variants=!std::memcmp(bytes.data()+pos,"RCCUES02",8);
        if(!variants&&std::memcmp(bytes.data()+pos,"RCCUES01",8))return false;
        pos+=8;
        unsigned ns=get(),ne=get();
        if(ns>128||ne>128)return false;
        sounds.resize(ns);cues.resize(ne);
        for(auto& s:sounds){
            s={get(),get(),get(),bytes.data()+pos};
            if(s.rate<4000||s.rate>48000||!s.frames||s.frames>s.rate*120||
               !s.channels||s.channels>2)return false;
            unsigned length=((s.frames+27)/28)*16*s.channels;
            if(length>bytes.size()-pos)return false;
            for(unsigned j=0;j<length;j+=16)
                if(s.bytes[j]>=0x50||s.bytes[j+1]>7)return false;
            pos+=length;
        }
        for(auto& e:cues){
            e.id=get();e.lane=get();
            unsigned n=get();if(!e.id||n>12)return false;
            e.layers.resize(n);
            for(auto& l:e.layers){
                l.sample=get();l.delay=get();
                const unsigned flags=get();
                l.loop=flags&1;l.upper=flags>>1;
                if(l.sample>=ns||l.delay>180000||l.upper>(variants?32767u:0u))return false;
            }
            unsigned previous=0;
            for(const auto& l:e.layers){
                if(bool(l.upper)!=bool(e.layers.front().upper)||(l.upper&&l.upper<=previous))return false;
                previous=l.upper;
            }
            if(previous&&previous!=32767)return false;
        }
        return pos==bytes.size();
    }
};
struct BankSpec {
    bool may;
    const char* label;
    unsigned length;
    char hash[65];
    unsigned actionLength;
    char actionHash[65];
    unsigned legacyLength;
    char legacyHash[65];
    unsigned priorLength=0;
    char priorHash[65]{};
    unsigned speechLength=0;
    char speechHash[65]{};
};
// Admit only exact conversion outputs, including May before the closing report.
inline constexpr BankSpec catalog[]={
    {true,"2-01",15117328,"3ca495143dc88072bbbb5479dd036e90f85557e9ab779a01da0904bd6aaa9d96",
                 13953032,"6c5a2e6f11ff8fca16622fde73cebce1c60af82805d1243e77aaed46d46f87aa",
                 13543604,"0c165b121c198ff1b705c61fe4f02b361e6c7e486696316da399aca574f69d3e",
                 13972784,"3279de06f1efcf8ebc50b6dfbfff6a63ff391d4e214e9e67eff008c1826ff8fc",
                 15021276,"f1c4753acc9300325db69bcd18fd563cb55cd4c1d18204e3b3f7dd22ff635d3c"},
    {false,"1-01",10855216,"c5ca318054ed9246581da13c00fddc40fcbd269573993ec8c2b75c167f81b7f8",
                  10835464,"9f16d95d416dd42fb03f4588909cf5e7e9c71ca251ee3ac8eb6223c33dff070a",
                  10456480,"74020427142e68015439be5b68bcf0e6c0e8e3850c026510f65ecc81c6907105"},
    {false,"2-01",11594376,"cadcde99f7d9f26bb828054562bd8d93e825430b408e306a3719d1c368a8cf72",
                  11574624,"84a879b2b7ad092c8e3d4d1219fca280bfec5dba73c3faaa0e25267db4777380",
                  11179904,"aebb1bdc7737a6b74bf044f8dadab04dfb793dc546c7dea7711b52b5251c105c"},
    {false,"3-01",20147764,"2b297bae71ab8e89951e1d5151cbbfb5e4a78f5a1c17b78f1a9bbe454d4e26be",
                  20128012,"e565745c348b5cc67957e0841067a4d5f0388b5f30ef8b9cb7cb078ee124e77b",
                  19751844,"937b8d3369fbc0bca692a0f5e79810022dbd41906dbf36105871d8078ebd815f"},
    {false,"4-01",18103332,"3395402aec9c8447fe9d893577e921645d541c2451fe3de0ff8b1003a5212e4a",
                  18083580,"850e3fc6f997a90ef289741fe689b87c54b92a1c7d1d8c6b3008c6589539960e",
                  17696464,"31146d5cf979dcf836f1fb2dbd97e1276137ed6b800001ad12e7104eae8defae"},
    {false,"12-01",10086832,"babffc611865d220e1f8fd39180c5802cda6846df6d77f20354c45bd7f83192f",
                   10067080,"fbb39f0813540dfe3082336f648864013765dcf6b5201e84522e3df29c202d02",
                   9571488,"7e6ee6f4924dc7f6cbc55dc1e30ef8606fdb06936ae16c4fce76b0c689397d6f"},
};
inline std::array<Mission,std::size(catalog)> missions;
inline unsigned pendingMission=0;
inline std::vector<int16_t> dispatch,rumble;
inline unsigned pendingIntro=0;
inline std::atomic<unsigned> command{};
static_assert(std::atomic<unsigned>::is_always_lock_free);

// Publish all four percentages together. Each 48 kHz block uses a single
// snapshot, including voices already playing when the setting changed.
inline std::atomic<unsigned> volume{0x64646464u};
struct Levels { float master=1,music=1,effects=1,speech=1; };
inline Levels GetLevels(){
    const unsigned v=volume.load(std::memory_order_relaxed);
    auto gain=[&](unsigned shift){return float((v>>shift)&255)/100.f;};
    return {gain(0),gain(8),gain(16),gain(24)};
}

// Single presentation-thread producer, one output thread. Tag requests with
// the map generation to discard queued dialogue on restart/return to menu.
struct Request {unsigned scene,id;float volume=1,pan=0;};
inline std::array<Request,64> queue{};
inline std::atomic<unsigned> head{},tail{};

struct Voice {
    const Sample* sound=nullptr;
    unsigned lane=0,delay=0,index=0,phase=0;
    bool loop=false,effect=false;
    float gain=0,pan=0;
    int previous[2]{},older[2]{},a[2]{},b[2]{};
    // Same predictor and truncation rules as ps2_audio.decode_adpcm.
    void Decode(unsigned n,int* out){
        constexpr int filter[][2]={{0,0},{60,0},{115,-52},{98,-55},{122,-60}};
        if(n==sound->frames){
            if(!loop){out[0]=out[1]=0;return;}
            previous[0]=previous[1]=older[0]=older[1]=0;
            n=0;
        }
        for(unsigned c=0;c<sound->channels;++c){
            auto block=sound->bytes+(c*((sound->frames+27)/28)+n/28)*16;
            const auto& f=filter[*block>>4];
            int nibble=(block[2+n%28/2]>>(4*(n&1)))&15;
            int prediction=(previous[c]*f[0]+older[c]*f[1])/64;
            int value=block[1]==7?0:prediction+(((nibble<8?nibble:nibble-16)*4096)>>(*block&15));
            older[c]=previous[c];previous[c]=value;
            out[c]=std::clamp(value,-32768,32767);
        }
        if(sound->channels==1)out[1]=out[0];
    }
    void Start(const Sample& sample,const Layer& layer,unsigned group){
        *this=Voice{};
        sound=&sample;lane=group;loop=layer.loop!=0;delay=48*layer.delay;
        // roll_call_dialogue._cues reserves lane 0 for music. The other
        // pinned script banks are voices except fire, camera shake and the
        // immediate truck door under 12-01's delayed WeGotMason line.
        effect=(lane>=PistolLoad&&lane<=PistolCock)||(lane>=0x60000000&&lane<0x60010000)||
               lane==0xd30bf7dd||lane==0x5c03b817||(lane==0x7c3c5901&&!layer.delay);
        gain=(lane?.85f:.35f)/32768.f;
        Decode(0,a);Decode(1,b);
    }
    void Add(float* dst,unsigned count,unsigned channels,const Levels& levels={}){
        const float scale=gain*(!lane?levels.music:effect?levels.effects:levels.speech);
        for(unsigned i=0;i<count;++i,dst+=channels){
            if(delay){--delay;continue;}
            float t=float(phase)/48000.f;
            float left=(float(a[0])+t*float(b[0]-a[0]))*scale;
            float right=(float(a[1])+t*float(b[1]-a[1]))*scale;
            dst[0]+=channels==1?(left+right)*.5f:left*(1-std::max(0.f,pan));
            if(channels>1)dst[1]+=right*(1+std::min(0.f,pan));
            phase+=sound->rate;
            if(phase<48000)continue;
            phase-=48000;
            if(++index==sound->frames){
                if(!loop){sound=nullptr;return;}
                index=0;
            }
            a[0]=b[0];a[1]=b[1];Decode(index+1,b);
        }
    }
};
inline void MissionAudio(float* dst,unsigned count,unsigned channels,unsigned state,const Levels& levels={}){
    static std::array<Voice,24> voices{};
    static unsigned previous=0,seed=0;
    const unsigned scene=state&~(opening|weaponMask);
    if(previous!=scene){voices={};previous=scene;seed=1;}
    const auto& bank=missions[((state&bankMask)/bankUnit)-1];
    unsigned read=tail.load(std::memory_order_relaxed);
    const unsigned end=head.load(std::memory_order_acquire);
    // A restart may have queued the next scene's first cue since Mix read
    // state. Leave that batch for the callback that sees the new scene.
    if((command.load(std::memory_order_acquire)&~(opening|weaponMask|frozen))!=scene)return;
    for(;read!=end;++read){
        auto request=queue[read%queue.size()];
        if(request.scene!=scene)continue;
        for(const auto& e:bank.cues)if(e.id==request.id){
            // Replace only the originating sound bank. Empty events silence
            // that bank, including its delayed calls, without stopping others.
            for(auto& v:voices)if(v.lane==e.lane)v.sound=nullptr;
            // AMPW alternatives share a single draw from [0,32767).
            // Keep this generator independent from the mission RNG.
            unsigned pick=0;
            if(!e.layers.empty()&&e.layers.front().upper){
                seed=seed*1664525u+1013904223u;
                pick=unsigned((uint64_t(seed)*32767)>>32);
            }
            for(auto& layer:e.layers){
                if(layer.upper&&pick>=layer.upper)continue;
                for(auto& v:voices)if(!v.sound){
                    v.Start(bank.sounds[layer.sample],layer,e.lane);
                    // Leave headroom for dialogue over continuous fire and
                    // simultaneous gunshots, impacts and explosions.
                    if(e.id==FireNear)v.gain=.14f/32768.f;
                    else if((e.id>=PistolLoad&&e.id<=PistolCock)||
                            (e.id>=0x60000000&&e.id<0x60010000))
                        v.gain=(e.id<=ShieldDown||e.id==Footstep||e.id==PistolCock?.50f:.31f)/32768.f;
                    v.gain*=request.volume;v.pan=request.pan;
                    break;
                }
                if(layer.upper)break;
            }
            break;
        }
    }
    tail.store(read,std::memory_order_release);
    for(auto& v:voices)if(v.sound)v.Add(dst,count,channels,levels);
    for(unsigned i=0;i<count;++i,dst+=channels){
        dst[0]=std::clamp(dst[0],-1.f,1.f);
        if(channels>1)dst[1]=std::clamp(dst[1],-1.f,1.f);
    }
}
inline void Publish(unsigned mode){
    // A new menu entry restarts playback even if no Mix ran between End/Begin.
    static unsigned generation=0;
    generation+=epoch;
    command.store(generation|mode,std::memory_order_release);
}

inline void Shots(float* buffer,unsigned count,unsigned channels,unsigned state,unsigned weapon,float level){
    struct Voice {const Clip* clip=nullptr;uint64_t phase=0;};
    static std::array<Voice,8> voices{};
    static unsigned last=0,cursor=0;
    if(last!=state){voices={};last=state;}
    if(weapon){
        const auto& bank=state&track?octoberBank:mayBank;
        voices[cursor++%voices.size()]={&bank[weapon],0};
    }
    for(auto& voice:voices){
        if(!voice.clip)continue;
        const auto& clip=*voice.clip;
        for(unsigned i=0;i<count;++i){
            size_t index=size_t(voice.phase/48000);
            if(index>=clip.count){voice.clip=nullptr;break;}
            int a=clip.samples[index],b=index+1<clip.count?clip.samples[index+1]:0;
            float t=float(voice.phase%48000)/48000.f;
            buffer[size_t(i)*channels]+=(float(a)+t*float(b-a))*(level*.5f/32768.f);
            voice.phase+=clip.rate;
        }
    }
    for(unsigned i=0;i<count;++i,buffer+=channels){
        buffer[0]=std::clamp(buffer[0],-1.f,1.f);
        if(channels>1)buffer[1]=buffer[0];
    }
}
}

inline bool LoadOpening(const Entry& entry){
    detail::pendingIntro=detail::pendingMission=0;
    try{
        auto path=std::filesystem::path(entry.path).replace_extension(".rcdia");
        std::vector<unsigned char> data;
        unsigned bank=0;
        for(unsigned i=0;i<std::size(detail::catalog);++i){
            const auto& spec=detail::catalog[i];
            if(spec.may!=entry.may||std::strcmp(spec.label,entry.label))continue;
            if(detail::Verified(path,spec.length,spec.hash,data)||
               (spec.speechLength&&detail::Verified(path,spec.speechLength,spec.speechHash,data))||
               (spec.priorLength&&detail::Verified(path,spec.priorLength,spec.priorHash,data))||
               detail::Verified(path,spec.actionLength,spec.actionHash,data)||
               detail::Verified(path,spec.legacyLength,spec.legacyHash,data))bank=i+1;
            break;
        }
        const bool prologue=!entry.may&&!std::strcmp(entry.label,"12-01");
        if(!bank){ // Original opening-only imports and the arena/test maps.
            if(!entry.may&&!prologue)
                return detail::Verified(path,16,"3a16899283705e41f564fc1c076a57acee446dc01a556b4c28ae5effc1c5a5f6",data);
            if(entry.may?!detail::Verified(path,1921936,"12003e9f47154b45b307509e7a00d2c6220c93497a447ec8534a4f527c7f0d58",data):
               !detail::Verified(path,1899064,"c914e9e02f5f9de0676531ab93d2274df73f61f451c4ba3a1e6887b53ff222fb",data))
                return false;
        }
        if(std::memcmp(data.data(),"RCDIA001",8))return false;
        unsigned frames=0;
        std::memcpy(&frames,data.data()+12,4);
        if(frames>(data.size()-16)/4)return false;
        if(frames){
            auto& pcm=entry.may?detail::dispatch:detail::rumble;
            if(pcm.empty()){
                pcm.resize(2*frames);
                std::memcpy(pcm.data(),data.data()+16,4*frames);
            }
        }
        if(bank&&detail::missions[bank-1].bytes.empty()){
            detail::Mission next;
            next.bytes=std::move(data);
            if(!next.Decode(16+4*frames))return false;
            detail::missions[bank-1]=std::move(next);
        }
        detail::pendingIntro=frames?(entry.may?1u:2u):0u;
        detail::pendingMission=bank;
        return true;
    }catch(const std::exception&){return false;}
}
inline void Cue(unsigned id,float volume=1,float pan=0){
    unsigned state=detail::command.load(std::memory_order_relaxed);
    if(!id||!(state&detail::owned)||!(state&detail::exploring)||!(state&detail::bankMask)||
       (state&detail::frozen))return;
    unsigned head=detail::head.load(std::memory_order_relaxed);
    if(head-detail::tail.load(std::memory_order_acquire)>=detail::queue.size())return;
    detail::queue[head%detail::queue.size()]={state&~(detail::opening|detail::weaponMask),id,volume,pan};
    detail::head.store(head+1,std::memory_order_release);
}
// One-shot world sounds use a listener snapshot. Dialogue, music, player
// controls and the nearby fire bed stay centered through camera turns.
inline void PlayCue(const Events::Sound& sound,Vec listener,float yaw){
    if(!sound.positional){Cue(sound.id);return;}
    Vec d=sound.position-listener;
    float distance=Length(d);
    float side=d.x*std::cos(yaw)-d.z*std::sin(yaw);
    Cue(sound.id,900.f/(900.f+std::max(0.f,distance-350.f)),.76f*side/std::max(80.f,distance));
}
inline bool LoadSounds(const std::filesystem::path& path){
    detail::pending=nullptr;
    try{return detail::LoadBank(path);}
    catch(const std::exception&){return false;}
}
// May has no music. A damaged October install leaves the current audio alone.
inline bool Begin(const std::filesystem::path& wav){
    try{if(!wav.empty()&&!detail::Load(wav))return false;}
    catch(const std::exception&){return false;}
    unsigned mode=wav.empty()?detail::owned:detail::owned|detail::track;
    if(detail::pending==(wav.empty()?&detail::mayBank:&detail::octoberBank))mode|=detail::effects;
    detail::Publish(mode);
    return true;
}
inline void Explore(bool playingMap,bool restart=false){
    unsigned state=detail::command.load(std::memory_order_relaxed)&~detail::weaponMask;
    if(!restart&&bool(state&detail::exploring)==playingMap)return;
    state&=~(detail::opening|detail::bankMask|detail::frozen);
    if(playingMap){
        constexpr unsigned mask=detail::epoch-detail::nextMap;
        state=(state&~mask)|((state+detail::nextMap)&mask)|detail::exploring;
        if(detail::pendingMission&&detail::catalog[detail::pendingMission-1].may==!(state&detail::track))
            state|=detail::pendingMission*detail::bankUnit;
        if(active&&!active->start&&detail::pendingIntro==((state&detail::track)?2u:1u))
            state|=detail::opening;
    }
    else state&=~detail::exploring;
    detail::command.store(state,std::memory_order_release);
}
// Presentation thread only. Keep the scene and any pending shot intact while
// the output thread can independently consume that shot.
inline void Pause(bool paused){
    constexpr unsigned required=detail::owned|detail::exploring;
    const unsigned state=detail::command.load(std::memory_order_relaxed);
    if((state&required)!=required||bool(state&detail::frozen)==paused)return;
    if(paused)detail::command.fetch_or(detail::frozen,std::memory_order_release);
    else detail::command.fetch_and(~detail::frozen,std::memory_order_release);
}
inline void End(){detail::Publish(0);}
inline void SetVolume(unsigned master,unsigned music,unsigned effects,unsigned speech){
    detail::volume.store(std::min(master,100u)|(std::min(music,100u)<<8)|
                         (std::min(effects,100u)<<16)|(std::min(speech,100u)<<24),
                         std::memory_order_relaxed);
}
inline void StopOpening(){detail::command.fetch_and(~detail::opening,std::memory_order_release);}
inline void Fire(unsigned weapon){
    constexpr unsigned required=detail::owned|detail::exploring|detail::effects;
    unsigned state=detail::command.load(std::memory_order_relaxed);
    if((state&required)!=required||(state&detail::frozen))return;
    if(weapon>=11&&weapon<=13)weapon=7; // AMPC shared swish
    const auto& bank=state&detail::track?detail::octoberBank:detail::mayBank;
    if(weapon>=bank.size()||!bank[weapon].rate)return;
    // The fastest burst is 50 ms between shots. Consume in the next 10 ms block.
    detail::command.store((state&~detail::weaponMask)|(weapon<<4),std::memory_order_release);
}

inline void MixOwned(float* b,unsigned frames,unsigned channels,unsigned state,const detail::Levels& levels){
    if(state&detail::exploring){
        if(state&detail::effects){
            unsigned weapon=(state&detail::weaponMask)>>4;
            unsigned clean=state&~detail::weaponMask,expected=state;
            if(weapon&&!detail::command.compare_exchange_strong(expected,clean))return;
            detail::Shots(b,frames,channels,clean&~detail::opening,weapon,levels.effects);
        }
        if(state&detail::bankMask)detail::MissionAudio(b,frames,channels,state,levels);
        if(state&detail::opening){
            static unsigned previous=0;
            static size_t at=0;
            const auto clean=state&~detail::weaponMask;
            if(clean!=previous){at=0;previous=clean;}
            const auto& samples=(state&detail::track)?detail::rumble:detail::dispatch;
            // May dispatch and sirens are one premixed speech recording.
            const float scale=((state&detail::track)?levels.effects:levels.speech)/32768.f;
            for(unsigned i=0;i<frames&&at+1<samples.size();++i,b+=channels,at+=2){
                const float l=samples[at]*scale,r=samples[at+1]*scale;
                b[0]=std::clamp(b[0]+(channels==1?(l+r)*.5f:l),-1.f,1.f);
                if(channels>1)b[1]=std::clamp(b[1]+r,-1.f,1.f);
            }
        }
        return;
    }
    if(!(state&detail::track))return;
    static unsigned last=0,phase=0;
    unsigned entry=state/detail::epoch;
    if(last!=entry){phase=0;last=entry;}
    // 36 kHz source / 48 kHz output = 3/4. Quarter-sample steps avoid drift.
    for(unsigned frame=0;frame<frames;++frame,b+=channels){
        unsigned i=phase/4,j=(i+1==detail::frames?0:i+1);
        float t=float(phase%4)*.25f;
        auto sample=[&](unsigned c){
            int a=detail::pcm[2*i+c],next=detail::pcm[2*j+c];
            return (float(a)+t*float(next-a))*(levels.music/32768.f);
        };
        if(channels==1)b[0]=(sample(0)+sample(1))*.5f;
        else {b[0]=sample(0);b[1]=sample(1);}
        phase+=3;
        if(phase>=4*detail::frames)phase-=4*detail::frames;
    }
}

// Called only by the 48 kHz output thread after rendering retail audio.
inline void Mix(float* b,unsigned frames,unsigned channels){
    const unsigned state=detail::command.load(std::memory_order_acquire);
    if(!(state&detail::owned)||!b||!channels)return;
    const size_t samples=size_t(frames)*channels;
    std::fill_n(b,samples,0.f);
    if(state&detail::frozen)return;
    const auto levels=detail::GetLevels();
    MixOwned(b,frames,channels,state,levels);
    // Master is post-limiter. Muted clips still advance and expire normally.
    if(levels.master!=1)for(size_t i=0;i<samples;++i)b[i]*=levels.master;
}
}
