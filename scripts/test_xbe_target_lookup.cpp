#define UC_BURNER_RELEASE
#undef NDEBUG
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>
static uint64_t checks=0;
#define CHECK(x) do{++checks;if(!(x))throw std::runtime_error(#x);}while(false)
struct Result {
    bool success=true;uint64_t finds=0;std::vector<unsigned> output,effects;
    std::array<unsigned,3> callback_counts{};
    std::map<uint64_t,std::vector<unsigned>> targets;
    std::map<unsigned,uint64_t> used;
};
namespace before {
#include "test_xbe_target_lookup_model.inc"
/* BEFORE */
#define UC_TARGET_LOOKUP_SCENARIOS
#include "test_xbe_target_lookup_model.inc"
#undef UC_TARGET_LOOKUP_SCENARIOS
}
namespace after {
#include "test_xbe_target_lookup_model.inc"
/* AFTER */
#define UC_TARGET_LOOKUP_SCENARIOS
#include "test_xbe_target_lookup_model.inc"
#undef UC_TARGET_LOOKUP_SCENARIOS
}
namespace unchecked {
#include "test_xbe_target_lookup_model.inc"
/* UNCHECKED */
#define UC_TARGET_LOOKUP_SCENARIOS
#include "test_xbe_target_lookup_model.inc"
#undef UC_TARGET_LOOKUP_SCENARIOS
}
template<class Backend>
static long long MeasureTargets(unsigned changes){
    Backend backend;backend.ledger=false;
    const auto start=std::chrono::steady_clock::now();
    unsigned sum=0;
    for(unsigned frame=0;frame<500;++frame){
        backend.frame_=frame;
        for(unsigned i=0;i<2000;++i){
            auto* t=backend.EnsureTarget({1,0x1000u+((i/2)%changes)*0x1000},bool(i&1));
            sum+=t->gw;
        }
    }
    const auto elapsed=std::chrono::steady_clock::now()-start;
    CHECK(sum==640000000);
    for(auto [key,value]:backend.target_used_)CHECK(value==499);
    return std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count();
}
template<class Backend, class State>
static long long MeasureBinds(unsigned changes) {
    Backend backend;
    backend.ledger=false;
    State s{};
    s.rs[0]=1;
    s.zs={1,0x2000};
    const auto start=std::chrono::steady_clock::now();
    unsigned sum=0;
    for(unsigned frame=0;frame<50;++frame){
        backend.frame_=frame;
        for(unsigned i=0;i<11000;++i){
            s.rt={1,0x1000u+((i/changes)%4)*0x2000};
            if(backend.BindTargets(s) && backend.BindTargets(s))sum+=backend.bound_rt_->gw;
        }
    }
    const auto elapsed=std::chrono::steady_clock::now()-start;
    CHECK(sum==352000000);
    return std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count();
}
int main(int argc,char** argv){try{
    if(argc==2&&std::string(argv[1])=="--bench-bind"){
        // Both use current ownership stamps. This times BindTargets only,
        // never the deliberately unchecked texture sampling path.
        unchecked::headers[1]={0x80001000,0,640,480};after::headers[1]={0x80001000,0,640,480};
        for(unsigned changes:{11000u,8u,1u})for(int i=0;i<12;++i){
            auto old=[](unsigned n){return MeasureBinds<unchecked::D3D12Backend,unchecked::State>(n);};
            auto now=[](unsigned n){return MeasureBinds<after::D3D12Backend,after::State>(n);};
            long long a,b;
            if(i%2){b=now(changes);a=old(changes);}
            else{a=old(changes);b=now(changes);}
            std::printf("%u %lld %lld\n",changes,a,b);
        }
        return 0;
    }
    if(argc==2&&std::string(argv[1])=="--bench"){
        before::headers[1]={0x80001000,0,640,480};after::headers[1]={0x80001000,0,640,480};
        for(unsigned change:{1u,8u,64u})for(int i=0;i<10;++i){
            long long a,b;
            if(i%2){b=MeasureTargets<after::D3D12Backend>(change);a=MeasureTargets<before::D3D12Backend>(change);}
            else{a=MeasureTargets<before::D3D12Backend>(change);b=MeasureTargets<after::D3D12Backend>(change);}
            std::printf("%u %lld %lld\n",change,a,b);
        }
        return 0;
    }
    after::D3D12Backend stamps;
    for(unsigned frame:{0u,1u,120u,121u}){
        stamps.frame_=frame;
        for(unsigned data:{0u,123u,123u,17u,0u}){
            stamps.MarkTargetUsed(data);
            CHECK(stamps.target_used_.at(data)==frame);
        }
    }
    after::D3D12Backend bound;
    after::headers[1]={0x80001000,0,640,480};
    after::State s{};
    s.rt={1,0x1000};s.zs={1,0x2000};s.rs[0]=1;
    CHECK(bound.BindTargets(s));
    const auto finds=bound.targets_.finds;
    bound.frame_++;
    CHECK(bound.BindTargets(s));
    CHECK(bound.targets_.finds==finds);
    CHECK(bound.target_used_.at(0x80001000)==bound.frame_);
    CHECK(bound.target_used_.at(0x80002000)==bound.frame_);
    s.rt.data=0x3000;
    CHECK(bound.BindTargets(s)&&bound.bound_rt_->data==0x80003000);
    after::headers[1].width=320;
    CHECK(bound.BindTargets(s)&&bound.bound_rt_->gw==320&&bound.bound_ds_->gw==320);
    after::headers[1].width=640;
    CHECK(bound.BindTargets(s)&&bound.bound_rt_->gw==640&&bound.bound_ds_->gw==640);
    uint64_t cases=0,saved=0;
    for(unsigned kind=0;kind<12;++kind)for(unsigned extent=0;extent<2;++extent)
    for(unsigned variant=0;variant<16;++variant)for(bool ext:{false,true})for(unsigned event=0;event<12;++event){
        if(event>=9&&!ext)continue;
        auto a=before::Run(kind,extent,variant,ext,event),b=after::Run(kind,extent,variant,ext,event);
        if(a.success!=b.success||a.output!=b.output||a.effects!=b.effects||a.targets!=b.targets||a.used!=b.used||a.callback_counts!=b.callback_counts){
            std::printf("FAIL kind=%u extent=%u variant=%u extension=%u event=%u: success=%u output=%u effects=%u targets=%u used=%u callbacks=%u\n",kind,extent,variant,ext,event,a.success==b.success,a.output==b.output,a.effects==b.effects,a.targets==b.targets,a.used==b.used,a.callback_counts==b.callback_counts);return 2;
        }
        CHECK(a.finds>=b.finds);if(ext)CHECK(a.finds==b.finds);
        saved+=a.finds-b.finds;++cases;
    }
    CHECK(saved>0);
    auto original=before::Run(3,0,0,false,5),unsafe=unchecked::Run(3,0,0,false,5);
    CHECK(original.output!=unsafe.output);
    std::puts("PASS negative witness: unconditional pointer reuse changes wide-filter flags after a current-header size change; narrowed size-checked candidate retains original output");
    std::printf("PASS %llu production-derived stage cases; %llu map lookups eliminated; exact selection/filter flags/resource-operation ledger/target metadata/freshness/extension callbacks; %llu assertions\n",(unsigned long long)cases,(unsigned long long)saved,(unsigned long long)checks);
    return 0;
}catch(const std::exception& e){std::printf("FAIL %s\n",e.what());return 1;}}
