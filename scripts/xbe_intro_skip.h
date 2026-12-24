#pragma once
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <array>

namespace trial_intro {
struct TitleGate {
    bool ready=false, pending=false;
    void Context(bool eligible) { ready=eligible;if(!ready)pending=false; }
    void Press(bool focused,bool repeat) { if(ready&&focused&&!repeat)pending=true; }
    bool Take() { const bool result=ready&&pending;pending=false;return result; }
};
// Physical edges outlive each movie object. Opening another movie never turns
// a still-held input into a new press, and no queued press crosses that boundary.
struct Gate {
    uint32_t owner=0, kind=0;
    unsigned keyboard=0, pending=0;
    bool ready=false, used=false;
    std::array<float,6> hold_seconds{};
    static constexpr float HoldDuration=.65f;
    bool held[6]={}, blocked[6]={}, consumed[6]={}; // keyboard, four pads, mouse

    void Context(uint32_t next, uint32_t movie, bool opening, bool eligible) {
        if(owner&&!next)for(unsigned i=0;i<6;++i)consumed[i]|=held[i];
        if(next!=owner||movie!=kind||opening){pending=0;used=false;hold_seconds.fill(0);}
        owner=next;kind=movie;ready=next&&eligible;
        if(!ready){pending=0;hold_seconds.fill(0);}
    }
    void Close(uint32_t previous) {
        if(owner&&owner==previous){
            for(unsigned i=0;i<6;++i)consumed[i]|=held[i];
            owner=kind=pending=0;ready=used=false;hold_seconds.fill(0);
        }
    }
    void FocusLost() {
        pending=0;hold_seconds.fill(0);
        for(auto& value:blocked)value=true;
    }
    void Poll(unsigned source,bool down,bool focused) {
        if(source>=6)return;
        if(!focused){blocked[source]=true;pending=0;hold_seconds.fill(0);held[source]=down;return;}
        if(!down){blocked[source]=consumed[source]=false;if(source==0||source==5){pending&=~(1u<<source);hold_seconds[source]=0;}}
        if(down&&!held[source]&&!blocked[source]&&owner&&ready&&!used)
            pending|=1u<<source;
        held[source]=down;
    }
    void Keyboard(unsigned mask,bool focused) {
        keyboard=mask;Poll(0,(mask&~2u)!=0,focused);Poll(5,(mask&2u)!=0,focused);
    }
    void Key(unsigned bit,bool down,bool focused) {
        Keyboard(down?keyboard|bit:keyboard&~bit,focused);
    }
    template<class Analog> void Pad(int port,uint32_t buttons,const Analog& analog,bool focused) {
        if(port<0||port>=4)return;
        bool down=buttons!=0;
        for(auto value:analog)down|=value>30; // ignore trigger noise, as XInput does
        Poll(unsigned(port)+1,down,focused);
    }
    void Advance(float seconds) {
        if(!owner||!ready||used||!std::isfinite(seconds)||seconds<=0)return;
        for(unsigned source:{0u,5u})
            if(held[source]&&!blocked[source]&&(pending&(1u<<source)))
                hold_seconds[source]=std::min(HoldDuration,hold_seconds[source]+seconds);
    }
    float Progress() const {
        if(!owner||!ready||used)return 0;
        float progress=0;
        for(unsigned source:{0u,5u})
            if(held[source]&&!blocked[source]&&(pending&(1u<<source)))
                progress=std::max(progress,hold_seconds[source]/HoldDuration);
        return progress;
    }
    bool Take(uint32_t screen,unsigned port) {
        if(!owner||owner!=screen||port>=4||!ready||used)return false;
        const unsigned mask=(1u<<(port+1))|(port==0?33u:0u);
        const unsigned eligible=pending&((hold_seconds[0]>=HoldDuration?1u:0u)|
                                         (hold_seconds[5]>=HoldDuration?32u:0u)|~33u);
        if(!(eligible&mask))return false;
        pending=0;used=true;
        for(unsigned i=0;i<6;++i)consumed[i]|=held[i];
        return true;
    }
    bool OwnsPad(int port,int keyboard_port=0) const {
        return port>=0&&port<4&&(owner||consumed[port+1]||(port==keyboard_port&&(consumed[0]||consumed[5])));
    }
};
}

void TrialIntroMovie(uint32_t owner,uint32_t kind,bool opening,bool ready);
bool TrialIntroTake(uint32_t owner,unsigned port);
void TrialIntroClose(uint32_t owner);
void TrialTitleContext(bool eligible);
bool TrialTitleTake();
void TrialTitleFinish();

void TrialIntroAdvance(float seconds);
float TrialIntroProgress();
bool TrialIntroPlaying();
