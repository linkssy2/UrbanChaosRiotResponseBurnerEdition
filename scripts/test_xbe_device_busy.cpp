// Production polling body with a held render queue: no false completion or repeated submissions.
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
#define CHECK(x) do {if(!(x)){std::fprintf(stderr,"failed line %d\n",__LINE__);std::exit(1);}}while(0)
enum class Op {Draw,Clear,GetReport,Flush};
enum class WaitFor {Flush};
struct Cmd{Op op;uint32_t a=0;};
struct Batch {uint64_t id=1;std::vector<Cmd> cmds;};
struct Probe {
    Batch current;Batch* cur_=&current;
    std::atomic<uint64_t> done_{0};uint64_t busy_probe_=0;
    bool unfenced_report_=false;
    std::vector<Batch> queued;
    uint64_t Submit(){auto id=current.id;queued.push_back(current);current={id+1,{}};return id;}
    void Wait(uint64_t id,WaitFor,const char*){done_.store(id);}
    /* METHOD */
    uint32_t Poll(uint32_t site,uint32_t owner,bool readable=true){
        struct {uint32_t esp;} ctx{0x10000};
        auto TrialGuestReadable=[&](uint32_t p,unsigned n){return readable&&p==ctx.esp&&n==20;};
        auto R32=[&](uint32_t p){CHECK(readable&&(p==ctx.esp||p==ctx.esp+16));return p==ctx.esp?site:owner;};
        auto* g_backend=this;
        /* POLL */
    }
};
int main(){
    Probe p;
    CHECK(!p.DeviceBusy() && p.queued.empty());
    p.current.cmds.push_back({Op::Draw});
    CHECK(p.DeviceBusy() && p.queued.size()==1);
    CHECK(p.queued[0].cmds.back().op==Op::Flush);
    for(int i=0;i<10000;++i)CHECK(p.DeviceBusy());
    CHECK(p.queued.size()==1); // The render worker has not completed its GPU wait.
    p.done_.store(1,std::memory_order_release);
    CHECK(!p.DeviceBusy());
    p.current.cmds.push_back({Op::Draw});p.Submit(); // Other submission path.
    CHECK(p.DeviceBusy() && p.queued.size()==3);
    p.done_.store(2);CHECK(p.DeviceBusy());
    p.done_.store(3);CHECK(!p.DeviceBusy());
    p.current.cmds.push_back({Op::Draw});CHECK(p.DeviceBusy());
    p.current.cmds.push_back({Op::Draw});CHECK(p.DeviceBusy());
    p.done_.store(4);CHECK(p.DeviceBusy());
    p.done_.store(5);CHECK(!p.DeviceBusy());
    Probe c;
    CHECK(!c.Poll(0x969B8,0xA21F7));
    for(unsigned i=0;i<35;++i){
        c.current.cmds={{Op::Draw,i},{Op::Clear,i}};
        CHECK(c.Poll(0x969B8,i?0xA21F7:0x9EA7E));
        CHECK(c.queued.size()==i+1&&c.busy_probe_==0);
        const auto& cmds=c.queued.back().cmds;
        CHECK(cmds.size()==2&&cmds[0].op==Op::Draw&&cmds[1].op==Op::Clear&&cmds[1].a==i);
    }
    c.done_.store(35); // renderer reached the last clear, GPU completion still unknown
    CHECK(c.DeviceBusy()&&c.queued.size()==36&&c.queued.back().cmds.back().op==Op::Flush);
    c.done_.store(36);CHECK(!c.DeviceBusy());
    for(unsigned i=0;i<4;++i){
        c.current.cmds.push_back({i==3?Op::Draw:Op::Clear});
        CHECK(c.Poll(i==0?0x969B9:0x969B8,i==1?0xA21F8:0xA21F7,i!=2));
        CHECK(c.queued.back().cmds.back().op==Op::Flush);
    }
    c.GetReport(42);c.Submit(); // pending visibility can cross a batch boundary
    c.current.cmds.push_back({Op::Clear});
    CHECK(c.Poll(0x969B8,0xA21F7)&&c.queued.back().cmds.back().op==Op::Flush);
    c.GetReport(43);c.Flush();
    c.current.cmds.push_back({Op::Clear});
    CHECK(c.Poll(0x969B8,0xA21F7)&&c.queued.back().cmds.back().op==Op::Clear);
    std::puts("device busy: ordinary polls, 35 ordered clears, caller guards and visibility barriers passed");
}
