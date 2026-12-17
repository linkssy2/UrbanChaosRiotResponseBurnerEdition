#include "xbe_roll_call_audio.h"
#include <cstdio>

namespace music=roll_call::music;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"line %d failed: %s\n",__LINE__,#x);return 1;}}while(0)

static bool blockIs(unsigned channels,float expected){
    std::vector<float> buffer(480*channels+2,.625f);
    music::Mix(buffer.data()+1,480,channels);
    return buffer.front()==.625f&&buffer.back()==.625f&&
        std::all_of(buffer.begin()+1,buffer.end()-1,[=](float f){return f==expected;});
}

static bool checkShot(unsigned id,const music::detail::Clip& clip,unsigned channels,double gain=1){
    if(!clip.count||!clip.rate)return false;
    music::Fire(id);
    bool audible=false;
    std::vector<float> block(480*channels);
    for(unsigned n=0;n<clip.count*48000ull/clip.rate+481;n+=480){
        music::Mix(block.data(),480,channels);
        for(unsigned i=0;i<480;++i){
            double index=double(n+i)*clip.rate/48000;
            unsigned j=unsigned(index);
            double t=index-j;
            double a=j<clip.count?clip.samples[j]:0,b=j+1<clip.count?clip.samples[j+1]:0;
            double expected=((1-t)*a+t*b)*gain/65536;
            audible|=expected!=0;
            for(unsigned c=0;c<channels;++c)
                if(std::abs(block[i*channels+c]-(c<2?expected:0))>1e-6)return false;
        }
    }
    return audible&&blockIs(2,0);
}

int wmain(int argc,wchar_t** argv){
    CHECK(argc==1||argc==2||argc==4);
    // A two-sample stereo ADPCM stream, two output frames per source sample.
    std::array<unsigned char,32> encoded{};
    encoded[0]=encoded[16]=12;encoded[2]=0x40;encoded[18]=0xc0;
    music::detail::Sample tone{24000,2,2,encoded.data()};
    music::detail::Voice voice;
    voice.Start(tone,{0,1,1},1);
    std::array<float,56*2> pulseOut{};
    voice.Add(pulseOut.data(),56,2);
    for(unsigned i=0;i<56;++i){
        float expected=(i<48?0.f:float(i%4==2?4:i%4==0?0:2))*(.85f/32768.f);
        CHECK(pulseOut[i*2]==expected&&pulseOut[i*2+1]==-expected);
    }
    voice.Start(tone,{0,0,0},1);
    voice.Add(pulseOut.data(),4,2);CHECK(!voice.sound);
    music::detail::Mission invalid;
    CHECK(!invalid.Decode(0));
    invalid.bytes.assign(16,0);std::memcpy(invalid.bytes.data(),"RCCUES01",8);
    invalid.bytes[8]=129;CHECK(!invalid.Decode(0));
    // Simulate the game restarting between Mix's state read and queue drain.
    music::detail::Publish(music::detail::owned|music::detail::exploring|music::detail::bankUnit);
    const unsigned old=music::detail::command.load();
    music::detail::Publish(music::detail::owned|music::detail::exploring|music::detail::bankUnit);
    music::Cue(42);
    music::detail::MissionAudio(pulseOut.data(),1,2,old);
    CHECK(music::detail::tail.load()!=music::detail::head.load());
    CHECK(blockIs(2,0));
    CHECK(music::detail::tail.load()==music::detail::head.load());
    // Weighted tracks choose one variant. Layering both would cancel to zero.
    std::array<unsigned char,32> inverse=encoded;
    std::swap(inverse[2],inverse[18]);
    auto& mock=music::detail::missions[0];
    mock.sounds={tone,{24000,2,2,inverse.data()}};
    mock.cues={{42,1,{{0,0,0,16384},{1,0,0,32767}}},{43,2,{{0,0,1}}},{44,2,{}},{45,2,{{0,1,0}}}};
    unsigned seen=0;
    for(unsigned j=0;j<24;++j){
        music::Cue(42);
        music::Mix(pulseOut.data(),4,2);
        CHECK(std::abs(pulseOut[4])==4*(.85f/32768.f)&&pulseOut[5]==-pulseOut[4]);
        seen|=pulseOut[4]<0?1:2;
    }
    CHECK(seen==3);
    music::PlayCue({42,{350,0,0},true},{},0);
    music::Mix(pulseOut.data(),4,2);
    CHECK(std::abs(pulseOut[4])<std::abs(pulseOut[5])&&std::abs(pulseOut[5])==4*(.85f/32768.f));
    music::PlayCue({42,{-1250,0,0},true},{},0);
    music::Mix(pulseOut.data(),4,2);
    CHECK(std::abs(pulseOut[5])<std::abs(pulseOut[4])&&std::abs(pulseOut[4])==2*(.85f/32768.f));
    music::Cue(43);CHECK(!blockIs(2,0));CHECK(!blockIs(2,0));
    music::Cue(44);CHECK(blockIs(2,0));
    // Preserve a queued event and its remaining delay, reject new input, and
    // resume mid-sample even across repeated presentation frames on pause.
    music::Cue(45);
    const unsigned queued=music::detail::head.load();
    music::Pause(true);music::Explore(true);music::Pause(true);music::Cue(44);
    for(unsigned c:{1u,2u,6u,8u})CHECK(blockIs(c,0));
    CHECK(music::detail::head.load()==queued&&music::detail::tail.load()==queued-1);
    music::Pause(false);
    music::Mix(pulseOut.data(),47,2);
    music::Pause(true);CHECK(blockIs(2,0));music::Pause(false);
    music::Mix(pulseOut.data(),2,2);
    CHECK(pulseOut[0]==0&&pulseOut[2]==0);
    music::Pause(true);CHECK(blockIs(2,0));music::Pause(false);
    music::Mix(pulseOut.data(),2,2);
    CHECK(pulseOut[0]==2*(.85f/32768.f)&&pulseOut[2]==4*(.85f/32768.f));
    music::Pause(true);music::Explore(true,true);
    CHECK(!(music::detail::command.load()&music::detail::frozen)&&blockIs(2,0));
    // One music, effect and NPC voice loop. Changing only the live mix must
    // keep their original timing, including through a muted output block.
    mock.cues={{51,0,{{0,0,1}}},{roll_call::PistolLoad,roll_call::PistolLoad,{{0,0,1}}},{53,0x109713e7,{{0,0,1}}}};
    music::detail::Publish(music::detail::owned|music::detail::exploring|music::detail::bankUnit);
    music::Cue(51);music::Cue(roll_call::PistolLoad);music::Cue(53);
    auto pulse=[&](float gain){
        music::Mix(pulseOut.data(),4,2);
        return pulseOut[4]==4*(gain/32768.f)&&pulseOut[5]==-pulseOut[4];
    };
    music::SetVolume(50,100,0,0);CHECK(pulse(.35f*.5f));
    music::SetVolume(100,0,50,0);CHECK(pulse(.50f*.5f));
    music::SetVolume(100,0,0,25);CHECK(pulse(.85f*.25f));
    music::SetVolume(0,100,100,100);
    music::Mix(pulseOut.data(),1,2);CHECK(pulseOut[0]==0&&pulseOut[1]==0);
    music::SetVolume(999,0,0,~0u);
    music::Mix(pulseOut.data(),1,2);CHECK(pulseOut[0]==2*(.85f/32768.f));
    for(unsigned lane:{0xd30bf7ddu,0x5c03b817u,0x6000002fu,0x7c3c5901u}){
        voice.Start(tone,{0,0,0},lane);CHECK(voice.effect);
    }
    voice.Start(tone,{0,1000,0},0x7c3c5901u);CHECK(!voice.effect);
    mock={};
    music::End();
    music::SetVolume(0,0,0,0);CHECK(blockIs(2,.625f)); // Never mute retail.
    music::SetVolume(100,100,100,100);
    CHECK(!music::LoadSounds(__FILE__));
    CHECK(blockIs(2,.625f));
    CHECK(!music::Begin(__FILE__));
    CHECK(blockIs(6,.625f));
    CHECK(music::Begin({}));
    CHECK(blockIs(8,0));
    music::Explore(true);CHECK(blockIs(2,0));
    music::Explore(false);CHECK(blockIs(6,0));
    music::End();CHECK(blockIs(8,.625f));

    // No disc required for synthetic interpolation and transition coverage.
    // Supply the locally extracted WAV to exercise the full production path.
    constexpr unsigned frames=479985,loop=frames*4/3;
    std::vector<int16_t> samples(frames*2);
    if(argc>=2){
        std::ifstream in(argv[1],std::ios::binary);
        CHECK(in.seekg(44).read(reinterpret_cast<char*>(samples.data()),frames*4));
    }else{
        for(unsigned i=0;i<samples.size();++i)samples[i]=int16_t(int(i%65536)-32768);
        std::copy(samples.begin(),samples.end(),music::detail::pcm.begin());
    }
    auto begin=[&](){
        if(argc>=2)return music::Begin(argv[1]);
        music::detail::Publish(music::detail::owned|music::detail::track);
        return true;
    };
    CHECK(begin());
    unsigned n=0;
    bool audible=false;
    auto check=[&](unsigned count,unsigned channels,double gain=1){
        std::vector<float> buffer(count*channels,.625f);
        music::Mix(buffer.data(),count,channels);
        for(unsigned i=0;i<count;++i,++n){
            double index=double(n%loop)*36000/48000;
            unsigned a=unsigned(index),b=(a+1)%frames;
            double t=index-a;
            auto sample=[&](unsigned c){return ((1-t)*samples[2*a+c]+t*samples[2*b+c])/32768;};
            for(unsigned c=0;c<channels;++c){
                double expected=channels==1?(sample(0)+sample(1))/2:c<2?sample(c):0;
                if(buffer[channels*i+c]!=expected*gain)return false;
                if(expected!=0)audible=true;
            }
        }
        return true;
    };
    music::Pause(true);CHECK(check(481,2)); // Only an active map can pause.
    music::SetVolume(50,50,0,0);CHECK(check(480,6,.25));
    music::SetVolume(100,0,100,100);CHECK(check(37,2,0));
    music::SetVolume(100,100,100,100);
    music::Explore(true);CHECK(blockIs(8,0));music::Pause(true);music::Explore(false);
    CHECK(check(37,6));
    CHECK(!music::Begin(__FILE__));
    CHECK(check(19,1));
    while(n<loop)CHECK(check(480,8));
    CHECK(n>loop&&audible);
    music::Explore(true);music::Pause(true);music::End();CHECK(blockIs(2,.625f));
    CHECK(begin());n=0;CHECK(check(480,2));
    CHECK(music::Begin({}));CHECK(blockIs(6,0));
    music::End();CHECK(blockIs(2,.625f));
    std::printf("PASS %s 36000 -> 48000 Hz, %u-frame loop, 1/2/6/8 channels, pause/restart/restore\n",
        argc>=2?"verified WAV":"synthetic",loop);

    // Optional arguments after menu.wav are the two locally converted banks.
    static constexpr int16_t mayVoicePcm[]={-32768,0,2048,32767,-1024,2048};
    if(argc==4){
        CHECK(music::LoadSounds(argv[2]));
        CHECK(music::LoadSounds(argv[2]));
    }else{
        music::detail::mayBank[1]={36749,6,mayVoicePcm};
        music::detail::pending=&music::detail::mayBank;
    }
    CHECK(music::Begin({}));
    music::Fire(1);music::Explore(true);CHECK(blockIs(6,0));
    music::Fire(3);music::Fire(999);CHECK(blockIs(8,0));
    CHECK(checkShot(1,music::detail::mayBank[1],6));
    music::SetVolume(50,0,50,0);CHECK(checkShot(1,music::detail::mayBank[1],2,.25));
    music::SetVolume(100,100,100,100);
    if(argc==4)CHECK(checkShot(4,music::detail::mayBank[4],1));
    music::Fire(1);music::Explore(false);music::Explore(true);CHECK(blockIs(8,0));
    music::Fire(1);
    music::Pause(true);CHECK(blockIs(2,0));music::Pause(false);
    CHECK((music::detail::command.load()&music::detail::weaponMask)==0x10);
    float one;
    music::Mix(&one,1,1);
    music::Pause(true);music::Fire(1);CHECK(blockIs(2,0));music::Pause(false);
    CHECK(!(music::detail::command.load()&music::detail::weaponMask));
    music::Fire(1);
    float two;
    music::Mix(&two,1,1);
    const auto& shot=music::detail::mayBank[1];
    float next=shot.samples[0]+(shot.samples[1]-shot.samples[0])*(float(shot.rate)/48000);
    CHECK(std::abs(two-one-next/65536)<1e-6f);
    music::Explore(false);music::Explore(true);CHECK(blockIs(8,0));
    CHECK(!music::LoadSounds(__FILE__));
    CHECK(checkShot(1,music::detail::mayBank[1],2));
    CHECK(music::Begin({}));music::Explore(true);music::Fire(1);CHECK(blockIs(2,0));
    music::End();CHECK(blockIs(6,.625f));
    if(argc==4){
        CHECK(music::LoadSounds(argv[3]));
        CHECK(music::Begin({}));music::Explore(true);music::Fire(1);CHECK(blockIs(2,0));
        CHECK(begin());n=0;CHECK(check(481,2));
        music::Explore(true);
        for(unsigned id:{0u,6u,9u,10u,14u,~0u})music::Fire(id);
        CHECK(blockIs(2,0));
        for(unsigned id:{1u,2u,3u,4u,5u,7u,8u,11u,12u,13u})
            CHECK(checkShot(id,music::detail::octoberBank[id>=11?7:id],8));
        music::Fire(1);music::Explore(false);CHECK(check(480,2));
        music::End();CHECK(blockIs(2,.625f));
        for(bool may:{true,false}){
            auto dir=std::filesystem::path(may?argv[2]:argv[3]).parent_path();
            const char* label=may?"2-01":"12-01";
            auto path=(dir/(std::string(label)+".rcmap")).string();
            auto cue=dir/(std::string(label)+".rcdia");
            if(!std::filesystem::exists(cue))continue;
            CHECK(music::LoadOpening({label,path.c_str(),roll_call::Kind::Mission,may}));
            CHECK(music::Begin(may?std::filesystem::path{}:std::filesystem::path(argv[1])));
            roll_call::active=std::make_unique<roll_call::Map>();
            music::Explore(true);
            const auto& pcm=may?music::detail::dispatch:music::detail::rumble;
            CHECK(pcm.size()>962);
            std::vector<float> output(pcm.size());
            music::Mix(output.data(),481,2);
            music::Pause(true);CHECK(blockIs(2,0));music::Pause(false);
            music::Mix(output.data()+962,unsigned(output.size()/2)-481,2);
            for(size_t i=0;i<output.size();++i)CHECK(output[i]==pcm[i]/32768.f);
            CHECK(blockIs(2,0));
            music::Explore(true,true);
            music::SetVolume(100,0,may?0:50,may?50:0);
            music::Mix(output.data(),unsigned(output.size()/2),2);
            for(size_t i=0;i<output.size();++i)CHECK(output[i]==pcm[i]/65536.f);
            music::SetVolume(100,100,100,100);
            music::Explore(true,true);
            music::StopOpening();CHECK(blockIs(2,0));
            roll_call::active->start=1;
            music::Explore(true,true);CHECK(blockIs(2,0));
            music::End();roll_call::active.reset();
            std::printf("PASS %s original cue, skip, checkpoint, exact stereo samples\n",label);
        }
        for(const auto& spec:music::detail::catalog){
            auto dir=std::filesystem::path(spec.may?argv[2]:argv[3]).parent_path();
            auto path=dir/(std::string(spec.label)+".rcdia");
            if(!std::filesystem::exists(path))continue;
            auto map=path.string();
            CHECK(music::LoadOpening({spec.label,map.c_str(),roll_call::Kind::Mission,spec.may}));
            if(!music::detail::pendingMission)continue; // Verified opening-only import.
            auto length=std::filesystem::file_size(path);
            bool speech=length==spec.length||length==spec.speechLength;
            bool dropsAvailable=speech||length==spec.priorLength;
            bool enhanced=dropsAvailable||length==spec.actionLength;
            CHECK(music::Begin(spec.may?std::filesystem::path{}:std::filesystem::path(argv[1])));
            CHECK(music::detail::pendingMission>0);
            const auto& bank=music::detail::missions[music::detail::pendingMission-1];
            CHECK(!bank.cues.empty()&&!bank.sounds.empty());
            unsigned animations=0,weighted=0,drops=0,cocks=0,reports=0;
            for(const auto& event:bank.cues){
                if(event.id==0x66b9a721u){
                    CHECK(event.lane==0xbce93aefu&&event.layers.size()==1);
                    const auto& layer=event.layers.front();
                    const auto& clip=bank.sounds[layer.sample];
                    CHECK(!layer.delay&&!layer.loop&&clip.rate==12000&&clip.frames==168019&&clip.channels==1);
                    ++reports;
                }
                if(event.id==roll_call::PistolCock){
                    CHECK(event.layers.size()==1);
                    const auto& clip=bank.sounds[event.layers.front().sample];
                    CHECK(clip.rate==22050&&clip.frames==3744);
                    ++cocks;
                }
                if(event.id==roll_call::GunFloorRattle||event.id==roll_call::BatDrop){
                    CHECK(event.id==event.lane&&event.layers.size()==2);
                    CHECK(event.layers[0].upper==16383&&event.layers[1].upper==32767);
                    for(const auto& l:event.layers)CHECK(!l.loop&&!l.delay);
                    drops|=event.id==roll_call::GunFloorRattle?1u:2u;
                }
                if(!event.layers.empty()&&event.layers.front().upper)++weighted;
                if(event.id>=0x40000000&&event.id<0x40010000){
                    CHECK(!event.layers.empty());
                    ++animations;
                }
                music::Explore(true,true);
                music::Cue(event.id);music::StopOpening();
                bool heard=false;
                unsigned delay=180000;
                for(const auto& l:event.layers)delay=std::min(delay,l.delay);
                for(unsigned block=0;block<(event.layers.empty()?2u:delay/10+300u);++block){
                    std::array<float,480*6> dst{};
                    music::Mix(dst.data(),480,6);
                    for(size_t i=0;i<dst.size();++i){
                        CHECK(std::abs(dst[i])<=1.f);
                        if(i%6>1)CHECK(dst[i]==0);
                        heard|=dst[i]!=0;
                    }
                    if(heard)break;
                }
                CHECK(heard==!event.layers.empty());
                music::Cue(event.id);music::Explore(true,true);
                CHECK(blockIs(2,0)); // drop stale queue entries and active voices
            }
            CHECK(drops==(dropsAvailable?3u:0u));
            CHECK(cocks==unsigned(spec.may&&speech));
            CHECK(reports==unsigned(spec.may&&length==spec.length));
            if(enhanced){
                CHECK(weighted>0);
                music::Cue(roll_call::FireNear);
                for(unsigned j=0;j<260;++j)blockIs(2,0);
                CHECK(!blockIs(2,0)); // After 2.6 s, beyond the end of the first fire loop.
                music::Cue(roll_call::FireFar);
                CHECK(blockIs(2,0));
            }
            music::End();CHECK(blockIs(6,.625f));
            CHECK(spec.may?animations==(speech?8u:0u):animations>0);
            std::printf("PASS %s %s, %zu samples, %zu mission cues, %u animation cues\n",
                spec.may?"May":"October",spec.label,bank.sounds.size(),bank.cues.size(),animations);
        }
    }
    std::printf("PASS %s weapon shots, resampling, overlap, transitions, missing IDs\n",
        argc==4?"May/October":"synthetic");
    return 0;
}
