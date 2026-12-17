// Native code-entry/toggle/reset paths plus the production host/guest queue.
#undef NDEBUG
#include <array>
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>
namespace cheat_test {
std::array<uint8_t,0x800000> memory{};
constexpr uint32_t P=0x5152b0,W=0x600000,L=0x601000,A=0x602000,V=0x603000,M=0x604000,S=0x7f0000;
bool committed=true;
bool fail_save=false;unsigned saves=0;
std::vector<uint32_t> events;
uint8_t* Data(){return memory.data();}
uint32_t Word(uint32_t p){uint32_t v;std::memcpy(&v,Data()+p,4);return v;}
void Put(uint32_t p,uint32_t v){std::memcpy(Data()+p,&v,4);}
}
namespace mem {bool IsCommitted(uint32_t page){return cheat_test::committed&&page<cheat_test::memory.size();}}
#include "../common/xbe_cheats.cpp"
namespace app {
std::recursive_mutex& UiLock(){static std::recursive_mutex mutex;return mutex;}
void Save(){
    if(cheat_test::fail_save)throw std::runtime_error("save failed");
    ++cheat_test::saves;
}
}
[[noreturn]] void x86_trap(X86Context&,uint32_t,const char*){std::abort();}
X86_FUNC(sub_000643E0);
X86_FUNC(sub_00057FC0){
    using namespace cheat_test;assert(Word(ctx.esp+4)==0x450958);events.push_back(0x57fc0);
    // Caller state, including SSE status, must not leak into the menu tick.
    ctx.eax=0xBAD;ctx.ecx=0xBAD;ctx.edx=0xBAD;ctx.xmm[4].u[2]=0xBAD;
    _mm_setcsr(0x1fa0);ctx.esp+=4;
}
void x86_icall(X86Context& ctx,uint8_t*,uint32_t target){
    using namespace cheat_test;assert(ctx.ecx==A);
    events.push_back(target);
    if(target==0x20000){assert(Word(ctx.esp+4)==0x450f88&&Word(ctx.esp+8)==0x3f800000);ctx.esp+=12;}
    else {assert(target==0x20004);events.push_back(Word(ctx.esp+4));ctx.esp+=8;}
    ctx.eax=0xBAD;ctx.ecx=0xBAD;ctx.edx=0xBAD;ctx.xmm[5].u[1]=0xBAD;
}
// NATIVE_CHEAT_CONTRACTS
#include "../common/xbe_cheats_native.inc"
// Execute the patched production reload routines with authored item definitions.
X86_FUNC(sub_000442D0){ctx.eax=0x4e55d0+cheat_test::Word(ctx.esp+4)*0xf0;ctx.esp+=4;}
X86_FUNC(sub_00044160){ctx.eax=cheat_test::Word(ctx.ecx+0x28);ctx.esp+=4;}
X86_FUNC(sub_00044210){ctx.eax=cheat_test::Word(ctx.ecx+0x24);ctx.esp+=4;}
X86_FUNC(sub_000434B0){ctx.eax=0;ctx.esp+=8;}
X86_FUNC(sub_00043890){ctx.eax=1;ctx.esp+=8;}
// AMMO_RELOAD_CONTRACTS
namespace cheat_test {
X86Context Context(){
    X86Context c{};c.esp=S;c.eax=11;c.ebx=13;c.ecx=17;c.edx=19;c.esi=23;c.edi=29;c.ebp=31;
    c.xmm[1].u[2]=37;c.cf=1;c.pf=1;c.zf=1;return c;
}
void Seed(uint32_t enabled=0,uint32_t known=0,bool restricted=false){
    trial_coop::Reset();memory.fill(0);committed=true;events.clear();TrialCheatsInvalidate();
    fail_save=false;saves=0;TrialCorpseShield=false;trial_cheats::Initialize();
    std::memcpy(Data()+0x501728,NativeTable,sizeof NativeTable);
    Put(0x51c4dc,W);Put(W+4,L);Put(W+0x6c,A);Put(A,V);
    Put(V+0x50,0x20000);Put(V+0x68,0x20004);
    Put(0x509a60,0x605000);Put(0x605000,0x606000);Put(0x606020,0x276e0);
    Put(0x5096e0,M);Data()[M+4]=restricted?0x10:0;
    Put(P,123);std::memcpy(Data()+P+4,"Nick Mason",11);
    for(unsigned i=0;i<trial_cheats::RetailCount;++i){
        Data()[P+0x179+cheats::offsets[i]]=uint8_t((enabled>>i)&1);
        Data()[P+0x188+cheats::offsets[i]]=uint8_t((known>>i)&1);
    }
    for(unsigned i=0;i<1024;++i)Data()[S-1024+i]=uint8_t(i*17+3);
}
void Step(uint64_t epoch=71,bool verified_main=false){
    auto c=Context();const auto before=c;_mm_setcsr(0x5f80);
    TrialCheatsUpdate(c,Data(),epoch,verified_main);
    assert(!std::memcmp(&c,&before,sizeof c)&&_mm_getcsr()==0x5f80);
}
void Parity(){
    unsigned comparisons=0;
    for(unsigned i=0;i<trial_cheats::RetailCount;++i)for(bool enabled:{false,true})for(bool known:{false,true}){
        const uint32_t bit=1u<<i;
        Seed((0x155u&~bit)|(enabled?bit:0),(0x2aau&~bit)|(known?bit:0));
        Step();const auto state=trial_cheats::Snapshot();assert(state.valid&&state.identity&&state.pause_epoch==71);
        const std::vector<uint8_t> initial(memory.begin(),memory.end());
        auto original=Context();original.esp-=64;original.ebp=original.esp+16;
        original.esi=i*(!enabled&&!known?20:5);original.edi=i;
        if(!enabled&&!known)OriginalActivate(original,Data());else OriginalToggle(original,Data());
        // The original UI has its own caller frame; the added action restores
        // its borrowed scratch stack instead of exposing that frame to the UI.
        std::memcpy(Data()+S-1024,initial.data()+S-1024,1024);
        const std::vector<uint8_t> expected(memory.begin(),memory.end());const auto expected_events=events;
        std::memcpy(Data(),initial.data(),initial.size());events.clear();
        assert(trial_cheats::Toggle(i,state)&&trial_cheats::Snapshot().pending);
        assert(!trial_cheats::Toggle(i,state));Step();
        assert(!std::memcmp(Data(),expected.data(),expected.size())&&events==expected_events);
        const auto after=trial_cheats::Snapshot();
        assert(after.valid&&!after.pending&&after.identity==state.identity&&after.enabled==(state.enabled^bit));
        Step();assert(events==expected_events);++comparisons;
    }
    std::printf("Cheats: %u native RAM/action comparisons passed\n",comparisons);
}
void StaleRequests(){
    for(unsigned fault=0;fault<12;++fault){
        Seed();Step();const auto state=trial_cheats::Snapshot();assert(trial_cheats::Toggle(6,state));
        uint64_t epoch=71;
        switch(fault){
        case 0:epoch=0;break;
        case 1:epoch=72;break;
        case 2:Put(P,124);break;
        case 3:Data()[P+4]='J';break;
        case 4:Put(0x51c4dc,W+0x100);break;
        case 5:Put(W+4,L+0x100);break;
        case 6:Data()[P+0x183]=1;break; // Native change after the copied UI state.
        case 7:Put(0x501728+6*20+8,1000);break;
        case 8:Put(0x501728+6*20+12,0xffffffffu);break;
        case 9:Put(W+0x6c,0);break;
        case 10:committed=false;break;
        case 11:Put(V+0x68,0);break;
        }
        const std::vector<uint8_t> bytes(memory.begin(),memory.end());Step(epoch);
        assert(!std::memcmp(Data(),bytes.data(),bytes.size())&&events.empty()&&!trial_cheats::Snapshot().pending);
        assert(!trial_cheats::Toggle(6,state));committed=true;
    }
    Seed();Step();const auto first=trial_cheats::Snapshot();
    assert(!trial_cheats::Toggle(trial_cheats::Count,first));
    auto stale=first;stale.pause_epoch=72;assert(!trial_cheats::Toggle(0,stale));
    stale=first;stale.identity++;assert(!trial_cheats::Toggle(0,stale));
    stale=first;stale.enabled^=1;assert(!trial_cheats::Toggle(0,stale));
    stale=first;stale.valid=false;assert(!trial_cheats::Toggle(0,stale));
    TrialCheatsInvalidate();assert(!trial_cheats::Toggle(0,first));Step();
    assert(trial_cheats::Snapshot().identity!=first.identity);
    // Invalid stack does not dispatch any native action or touch state.
    auto current=trial_cheats::Snapshot();assert(trial_cheats::Toggle(0,current));
    auto c=Context();c.esp=0x10000;TrialCheatsUpdate(c,Data(),71,false);
    assert(events.empty()&&!trial_cheats::Snapshot().pending&&!(trial_cheats::Snapshot().enabled&1));
}
// CAMPAIGN_LIST
void CampaignUnlocks(){
    Seed();Put(0x509a60,0);Step(71,true);
    // New profile with no completion history, using the retail emergency schedule.
    constexpr unsigned schedule[]={1,2,4,6,8,10};
    std::memcpy(Data()+0x4e75c0,schedule,sizeof schedule);
    Put(P+0x14,0);Put(P+0x18,0);
    for(unsigned i=0;i<17;++i)Put(P+0x88+8*i,0xffffffffu);
    auto check=[](bool levels,bool terror){
        auto ctx=Context();auto* base=Data();ctx.eax=P;
        constexpr unsigned rows=0x620000;
        Put(ctx.esp+4,rows);
        sub_0026EF70(ctx,base);
        assert(ctx.eax==(levels?17u:1u));
        unsigned missions=0,emergencies=0;
        for(unsigned i=0;i<ctx.eax;++i){
            const auto a=Word(rows+i*12),b=Word(rows+i*12+4);
            assert(base[rows+i*12+8]==1);
            if(a==0xffffffffu){assert(b==emergencies);++emergencies;}
            else{assert(a==missions&&b==0xffffffffu);++missions;}
        }
        assert(missions==(levels?11u:1u)&&emergencies==(levels?6u:0u));
        ctx.eax=P;
        // CAMPAIGN_READ_0026EF9E
        assert(bool(ctx.ecx&255)==levels);
        // CAMPAIGN_READ_0026F05B
        assert(bool(ctx.ecx&255)==levels);
        // CAMPAIGN_READ_00271615
        assert(bool(ctx.ecx&255)==terror);
        // CAMPAIGN_READ_00271628
        assert(bool(ctx.ecx&255)==levels);
    };
    check(false,false);
    for(unsigned i:{1u,3u}){
        assert(trial_cheats::Toggle(i,trial_cheats::Snapshot()));Step(71,true);
        check(true,i==3);
    }
    TrialCheatsInvalidate();check(true,true); // Navigate away from the editor.
    assert(trial_coop::Request());check(false,false);
    trial_coop::Reset();trial_coop::SetActive(true);check(false,false);
    trial_coop::Reset();Put(0x509a60,0x605000);Put(0x606020,0x276f0);check(false,false);
    Put(0x606020,0x276e0);check(true,true);
    Put(0x509a60,0);Step(71,true);
    assert(trial_cheats::Toggle(1,trial_cheats::Snapshot()));Step(71,true);check(false,true);
    assert(trial_cheats::Toggle(3,trial_cheats::Snapshot()));Step(71,true);check(false,false);
    std::puts("PASS campaign and difficulty reads after leaving Cheats, including multiplayer isolation");
}
void MainMenuWithoutMission(){
    // The settled main menu can precede creation of a mission controller.
    for(unsigned scene:{0u,1u,2u}){
        Seed();Put(0x509a60,0);
        if(scene==0)Put(0x51c4dc,0);
        if(scene==1)Put(W+4,0);
        // Scene 2 matches the live frontend with a loaded backdrop and no controller.
        Step();assert(!trial_cheats::Snapshot().valid);
        Step(71,true);assert(trial_cheats::Snapshot().valid);
        for(unsigned i=0;i<trial_cheats::Count;++i){
            for(unsigned pass=0;pass<2;++pass){
                assert(trial_cheats::Toggle(i,trial_cheats::Snapshot()));Step(71,true);
                const auto state=trial_cheats::Snapshot();
                assert(state.valid&&!state.pending&&state.enabled==(pass?0u:1u<<i));
                assert(!trial_cheats::CorpseShieldEnabled(Data()));
            }
        }
        assert(trial_cheats::Toggle(0,trial_cheats::Snapshot()));
        Put(0x509a60,0x605000);Step(71,true);assert(!trial_cheats::Snapshot().enabled);
        Put(0x606020,0x276f0);Step(71,true);assert(!trial_cheats::Snapshot().valid);
        Put(0x509a60,0);trial_coop::SetActive(true);Step(71,true);assert(!trial_cheats::Snapshot().valid);
    }
    std::puts("PASS main menu toggles before mission creation and stale controller rejection");
}
void PermissionAndReset(){
    // Main Menu can toggle native profile flags without a loaded campaign.
    Seed();Put(W+4,0);Step();assert(trial_cheats::Snapshot().valid);
    assert(trial_cheats::Toggle(0,trial_cheats::Snapshot()));Step();
    assert(trial_cheats::Snapshot().enabled==1&&!trial_cheats::Snapshot().pending);
    Put(W+4,0xfffffff0);Step();assert(!trial_cheats::Snapshot().valid);

    for(unsigned i=0;i<trial_cheats::RetailCount;++i){
        Seed(0,0,true);auto permission=Context();permission.esi=i*20;OriginalPermission(permission,Data());
        const bool allowed=permission.eax!=0;Step();assert(trial_cheats::Toggle(i,trial_cheats::Snapshot()));Step();
        assert(bool(trial_cheats::Snapshot().enabled&(1u<<i))==allowed);
        assert(Data()[P+0x188+cheats::offsets[i]]==uint8_t(allowed));
        if(!allowed)assert(events.empty());
        // Once originally discovered, toggling uses the retail toggle route.
        Seed(0,1u<<i,true);Step();assert(trial_cheats::Toggle(i,trial_cheats::Snapshot()));Step();
        assert(trial_cheats::Snapshot().enabled==(1u<<i));
        assert(trial_cheats::Toggle(i,trial_cheats::Snapshot()));Step();assert(!trial_cheats::Snapshot().enabled);
    }
    Seed(0x3ff,0x3ff);auto c=Context();OriginalReset(c,Data());Step();
    assert(trial_cheats::Snapshot().enabled==((1u<<1)|(1u<<3)));
    for(unsigned i=0;i<trial_cheats::RetailCount;++i)assert(Data()[P+0x188+cheats::offsets[i]]==1);
}
void CustomOption(){
    constexpr unsigned index=trial_cheats::CorpseShield;
    constexpr uint32_t bit=1u<<index;
    Seed();Step();assert(!trial_cheats::CorpseShieldEnabled(Data()));
    const auto first=trial_cheats::Snapshot();
    const std::vector<uint8_t> before(memory.begin(),memory.end());
    assert(trial_cheats::Toggle(index,first));
    assert(TrialCorpseShield&&trial_cheats::CorpseShieldEnabled(Data())&&saves==1);
    assert(trial_cheats::Snapshot().enabled==bit&&!trial_cheats::Snapshot().pending);
    assert(!std::memcmp(Data(),before.data(),before.size())&&events.empty());
    assert(!trial_cheats::Toggle(index,first)&&saves==1);
    Step();assert(trial_cheats::Snapshot().enabled==bit&&!std::memcmp(Data(),before.data(),before.size())&&events.empty());

    // This host setting survives retail cheat reset, profile changes and UI closure.
    auto c=Context();OriginalReset(c,Data());Step();
    assert(trial_cheats::Snapshot().enabled==bit&&trial_cheats::CorpseShieldEnabled(Data()));
    events.clear();
    Put(P,124);Step();assert(trial_cheats::Snapshot().enabled==bit);
    TrialCheatsInvalidate();assert(trial_cheats::CorpseShieldEnabled(Data()));Step();
    const auto current=trial_cheats::Snapshot();
    assert(!trial_cheats::Toggle(index,first));
    fail_save=true;
    assert(!trial_cheats::Toggle(index,current));
    assert(TrialCorpseShield&&trial_cheats::CorpseShieldEnabled(Data())&&saves==1);
    assert(trial_cheats::Snapshot().enabled==bit&&!trial_cheats::Snapshot().pending);
    fail_save=false;
    assert(trial_cheats::Toggle(index,current));Step();
    assert(!TrialCorpseShield&&!trial_cheats::CorpseShieldEnabled(Data())&&saves==2);
    assert(!trial_cheats::Snapshot().enabled&&events.empty());

    TrialCorpseShield=true;trial_cheats::Initialize();Step();
    assert(trial_cheats::CorpseShieldEnabled(Data())&&trial_cheats::Snapshot().enabled==bit);
    TrialCorpseShield=false;trial_cheats::Initialize();
}
}
void CheckUnlimitedAmmo(){
    using namespace cheat_test;
    constexpr unsigned categories[]={2,2,0,0,0,0,0,0,1,2,0,1,1,1,1,2,0,0,0,0,0,0,0,0,0,0,1};
    unsigned checks=0;
    for(unsigned enabled:{0u,1u,255u})for(unsigned item=0;item<27;++item)
    for(unsigned reserve:{0u,2u,90u})for(unsigned loaded:{0u,3u,10u}){
        Seed();Data()[P+0x187]=uint8_t(enabled);
        const unsigned definition=0x4e55d0+item*0xf0,weapon=0x610000,storage=0x611000;
        Put(definition+8,categories[item]);Put(definition+0x24,10);Put(definition+0x28,5);
        Put(weapon+4,item);Put(weapon+0xc,loaded);Put(weapon+0x10,storage);Put(storage,reserve);
        Data()[weapon+0x50]=1;
        const unsigned amount=enabled&&categories[item]==0?10-loaded:std::min(10-loaded,reserve);
        auto c=Context();c.ecx=weapon;sub_00043C00(c,Data());
        assert(c.eax==amount&&c.esp==S+4&&Word(storage)==reserve&&Word(weapon+0xc)==loaded);
        c=Context();c.ecx=weapon;sub_00043C80(c,Data());
        assert(c.esp==S+4&&c.esi==23&&c.edi==29);
        assert(Word(weapon+0xc)==loaded+amount&&!Data()[weapon+0x50]);
        assert(Word(storage)==(enabled&&categories[item]==0?reserve:reserve-amount));
        if(loaded){
            Put(weapon+0xc,loaded);c=Context();c.esi=weapon;c.edi=definition;c.eax=item;
            ShotConsumption(c,Data());
            const bool preserved=(enabled&&categories[item]==1)||item==24||item==25||item==26;
            assert(Word(weapon+0xc)==loaded-unsigned(!preserved));
            assert(c.esp==S); // Throw/fire continuation remains in the original function.
        }
        ++checks;
    }
    std::printf("Unlimited ammo: %u production reload cases (all items, empty reserves, disabled cheat) passed\n",checks);
}
void CheckMultiplayerPolicy(){
    using namespace cheat_test;
    for(unsigned mode=0;mode<4;++mode){
        Seed(0x3ff,0x3ff);TrialCorpseShield=true;trial_cheats::Initialize();Step();
        const auto prior=trial_cheats::Snapshot();assert(prior.valid);
        assert(trial_cheats::Toggle(9,prior));
        if(mode==0)assert(trial_coop::Request());
        if(mode==1)trial_coop::SetActive(true);
        if(mode==2)Put(0x606020,0x276f0); // Non-solo/native network controller.
        if(mode==3)Put(0x509a60,0); // Unknown mode fails closed.
        Step();assert(!trial_cheats::Snapshot().valid);
        assert(!trial_cheats::Toggle(9,prior)&&!trial_cheats::CorpseShieldEnabled(Data()));
        for(unsigned i=0;i<trial_cheats::RetailCount;++i){
            const auto at=P+0x179+cheats::offsets[i];
            assert(Data()[at]==1&&trial_cheat_policy::Read(Data(),at)==0);
            assert(Data()[P+0x188+cheats::offsets[i]]==1);
        }
        // Real patched gun reload and throwable consumption must ignore saved On.
        constexpr unsigned weapon=0x610000,storage=0x611000,definition=0x4e55d0;
        Put(definition+8,0);Put(definition+0x24,10);Put(definition+0x28,5);
        Put(weapon+4,0);Put(weapon+0xc,3);Put(weapon+0x10,storage);Put(storage,2);
        auto c=Context();c.ecx=weapon;sub_00043C80(c,Data());
        assert(Word(storage)==0&&Word(weapon+0xc)==5);
        Put(definition+8,1);Put(weapon+0xc,3);
        c=Context();c.esi=weapon;c.edi=definition;c.eax=8;ShotConsumption(c,Data());
        assert(Word(weapon+0xc)==2);
        // Unrelated game fields and saved single-player preferences are untouched.
        Data()[weapon+0x187]=91;assert(trial_cheat_policy::Read(Data(),weapon+0x187)==91);
        trial_coop::Reset();Put(0x509a60,0x605000);Put(0x606020,0x276e0);Step();
        assert(trial_cheats::Snapshot().enabled==0x7ff&&trial_cheats::CorpseShieldEnabled(Data()));
        assert(trial_cheat_policy::Read(Data(),P+0x187)==1);
    }
    std::puts("Cheat isolation: pending/active co-op, native multiplayer, unknown mode, saved flags, ammo and return to solo passed");
}
int main(){
    CheckMultiplayerPolicy();
    CheckUnlimitedAmmo();
    cheat_test::CampaignUnlocks();cheat_test::MainMenuWithoutMission();cheat_test::Parity();cheat_test::StaleRequests();cheat_test::PermissionAndReset();cheat_test::CustomOption();
    std::puts("Cheats: profile-shared native toggles, discovery, sound refresh, stale contexts, permissions and reset policy passed");
}
