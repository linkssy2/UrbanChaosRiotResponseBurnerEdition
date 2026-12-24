#undef NDEBUG
#include <cassert>
#include <cstdio>
#include "xbe_coop_menu.h"
using namespace trial_coop;
static TrialFrontendFrame Main(){
    TrialFrontendFrame f{};f.list_kind=1;
    auto& s=f.source;s.epoch=7;s.screen=0x600000;s.owner=0x601000;s.kind=UC_HF_LIST;s.count=3;
    auto& r=s.rows[1];r.row=0x602000;r.index=1;r.enabled=1;r.actions=UC_HF_ROW_ACTIVATE;r.callback=0x271730;
    std::strcpy(r.label,"NewFrontend-Singleplayer-1");return f;
}
int main(){
    auto main=Main();MenuState m;UcHybridFrontendAction action{};
    Reset();SetAvailable(false);assert(!m.Begin(main));SetAvailable(true);
    assert(CampaignRow(main)==1); // The route is identified, never assumed row zero.
    for(unsigned first=0;first<CharacterCount;++first)for(unsigned second=0;second<CharacterCount;++second){
        Reset();m={};assert(m.Begin(main));m.Choose(0,first);m.Choose(1,second);
        assert(!m.Submit(main,action));m.Confirm(0);assert(!m.Submit(main,action));m.Confirm(1);
        assert(!m.ready[1]&&!m.Submit(main,action)&&!Requested());
        m.SetConnected(0,true);m.Confirm(1);
        auto changed=main;changed.source.epoch++;assert(!m.Submit(changed,action));
        changed=main;changed.source.rows[1].row++;assert(!m.Submit(changed,action));
        changed=main;changed.source.rows[1].callback=0x256900;assert(!m.Submit(changed,action));
        changed=main;changed.source.rows[1].enabled=0;assert(!m.Submit(changed,action));
        assert(m.Submit(main,action)&&Requested()&&!Active());
        assert(Selected(0)==Character(first)&&Selected(1)==Character(second));
        assert(action.epoch==7&&action.screen==0x600000&&action.owner==0x601000&&action.row==0x602000&&action.index==1&&action.kind==UC_HF_ACTIVATE);
        assert(!m.Submit(main,action));m.Choose(0,(first+1)%CharacterCount);assert(Selected(0)==Character(first));
        m.Observe({});assert(Requested());m.Observe(main);assert(Requested());
        auto levels=main;levels.source.kind=UC_HF_LEVELS;levels.source.owner++;levels.source.epoch++;
        m.Observe(levels);assert(m.phase==MenuState::Campaign);
        auto fading=main;fading.source.source_kind|=UC_HF_TRANSITION;m.Observe(fading);assert(Requested());
        m.Observe(main);assert(!Requested()&&m.phase==MenuState::Idle);
    }
    Reset();m={};auto changed=main;std::strcpy(changed.source.rows[1].label,"NewFrontEnd-PlayDemo-1");
    assert(!m.Begin(changed));changed=main;changed.source.rows[1].actions=0;assert(!m.Begin(changed));
    assert(m.Begin(main));m.SetConnected(0,true);m.Move(0,-1);assert(m.choice[0]==CharacterCount-1&&m.choice[1]==0);
    m.Confirm(0);m.Move(0,1);assert(m.choice[0]==0&&!m.ready[0]);
    m.Move(1,1);m.Confirm(1);assert(m.choice[1]==1&&m.ready[1]&&!m.ready[0]);
    changed=main;changed.source.screen++;m.Observe(changed);assert(m.phase==MenuState::Idle&&!Requested());
    assert(m.Begin(main));m.SetConnected(0,true);m.Confirm(0);m.Confirm(1);assert(m.Submit(main,action));
    m.Cancel();assert(!Requested()); // Explicit campaign Back and Single Player.
    SetActive(true);assert(!m.Begin(main));SetActive(false);
    assert(m.Begin(main));m.SetConnected(0,true);m.Confirm(0);m.Confirm(1);assert(m.Submit(main,action));
    auto levels=main;levels.source.kind=UC_HF_LEVELS;m.Observe(levels);SetActive(true);
    m.Observe(main);assert(m.phase==MenuState::Leaving&&Active()&&Requested());
    SetActive(false);m.Observe({});assert(m.phase==MenuState::Idle&&!Requested());
    assert(m.Begin(main));m.Cancel();
    // Each connected device is available to either player, even when slot 0 is absent.
    for(unsigned mask=1;mask<=3;++mask){
        assert(m.Begin(main));m.SetConnected(0,(mask&1)!=0);m.SetConnected(1,(mask&2)!=0);
        assert(m.layout.first==(mask==3?0:-1)&&m.layout.second==(mask==1?0:1));
        for(unsigned player=0;player<2;++player){
            const int original=m.layout.Port(player);
            m.Confirm(0);m.Confirm(1);assert(m.CanContinue());
            m.CycleDevice(player,1);
            assert(!m.ready[0]&&!m.ready[1]&&m.layout.Valid()&&m.layout.Port(player)!=original);
            assert(m.Present(m.layout.first)&&m.Present(m.layout.second));
            m.CycleDevice(player,-1);assert(m.layout.Port(player)==original);
        }
        m.Cancel();
    }
    for(int first=-1;first<=1;++first)for(int second=-1;second<=1;++second){
        if(first==second)continue;
        assert(m.Begin(main));m.SetConnected(0,true);m.SetConnected(1,true);
        m.Assign(0,first);m.Assign(1,second);
        m.Confirm(0);m.Confirm(1);
        assert(m.Submit(main,action)&&Port(0)==first&&Port(1)==second);
        m.Cancel();
    }
    assert(m.Begin(main));m.SetConnected(0,true);m.CycleDevice(0,1);
    assert(m.layout.first==0&&m.layout.second==-1);
    m.Confirm(0);m.Confirm(1);m.SetConnected(1,true);assert(m.CanContinue());
    m.SetConnected(0,false);assert(!m.ready[0]&&m.ready[1]&&!m.Submit(main,action));
    m.SetConnected(0,true);assert(!m.CanContinue()&&m.layout.first==0&&m.layout.second==-1);
    m.Confirm(0);assert(m.Submit(main,action)&&Keyboard(1)&&Port(0)==0);
    m.Cancel();
    MenuPad pad;
    assert(!pad.Sample(true,4));assert(!pad.Sample(true,4));assert(!pad.Sample(true,0));
    assert(pad.Sample(true,4)==4);assert(!pad.Sample(true,4));
    assert(!pad.Sample(false,0)&&!pad.connected&&!pad.released);
    assert(!pad.Sample(true,4));assert(!pad.Sample(true,0));assert(pad.Sample(true,8)==8);
    Reset();puts("co-op menu: all character pairs, exact campaign identity, readiness, disconnect, handoff and cancellation passed (offline)");
}
