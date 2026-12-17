// The two guest tables have gaps. Keep all neighboring state, including the
// non-deferred suffix of each texture stage, byte-identical.
struct Deferred {
    static constexpr uint32_t kStageStates = 32, kRenderState = 4, kTextureState = 688;
    std::array<uint8_t, 1216> bytes;
    State g_state{};
    const void* HostPtr(uint32_t p) const { return bytes.data() + p; }
    uint32_t R32(uint32_t p) const {
        uint32_t v;
        std::memcpy(&v, HostPtr(p), 4);
        return v;
    }
    /* OLD_SYNC */
    /* SYNC */
};
static void TestDeferred() {
    Deferred x{}, y{};
    for (unsigned i = 0; i < x.bytes.size(); ++i) {
        x.bytes[i] = y.bytes[i] = uint8_t(i * 3 + 1);
        x.Before();
        y.After();
        assert(x.g_state.rs == y.g_state.rs && x.g_state.tss == y.g_state.tss);
    }
}


static void Change(State& s,unsigned i, unsigned mode) {
    if(mode==0)return;
    s.SetSimple(i%125,i+1);s.streams[i%2].vb=i;
    s.textures[i%3]=i*2;s.vsc[i%48][1]=float(i);s.MarkVertexConstants(i%48,1);
    if(mode==1)return;
    s.rs[3]=s.rs[11]=i;s.tss[i%4][1]=i;
    s.fixed_dirty=true;s.transforms[256][13]=float(i);s.uc_prompt_variant=i%2;
    if(mode==2)return;
    for(auto r:ranges)for(size_t j=0;j<r.len;j+=64)
        reinterpret_cast<unsigned char*>(&s)[r.off+j]=static_cast<unsigned char>(i);
    s.MarkVertexConstants(0,192);
}
template<class Q> double Time(unsigned mode){
    State s;s.fixed_tracked=true;s.TrackSimple();s.TrackVertexConstants();Q q;
    q.cur_->bytes.reserve(512000);q.cur_->cmds.reserve(100);
    const auto a=std::chrono::steady_clock::now();
    for(unsigned i=0;i<80000;++i){
        Change(s,i,mode);q.Queue(s);if(i%32==31){sink=sink+q.cur_->bytes.size()+q.cur_->cmds.size();q.Discard();}
    }
    return std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-a).count()/80000;
}
int main(int argc,char**argv){
    TestDeferred();
    Check q;State a,b;
    for(unsigned m=0;m<4;++m){
      b.fixed_tracked=true;a.TrackSimple();a.TrackVertexConstants();b.TrackSimple();b.TrackVertexConstants();
      for(unsigned i=0;i<512;++i){Change(a,i,m);Change(b,i,m);q.Queue(a,b);} q.Drain();
    }
    for(auto r:ranges)for(size_t j=0;j<r.len;++j){
        reinterpret_cast<unsigned char*>(&a)[r.off+j]^=1;
        reinterpret_cast<unsigned char*>(&b)[r.off+j]^=1;
        a.fixed_dirty=b.fixed_dirty=true;a.MarkVertexConstants(0,192);b.MarkVertexConstants(0,192);q.Queue(a,b);
    }
    q.Drain();
    // Same-address device reset, untracked sources, source switches and shared tail block.
    State raw;
    for(unsigned i=0;i<64;++i) {
        a=State{};b=State{};
        a.TrackSimple();b.TrackSimple();b.fixed_tracked=true;
        a.material[0]=b.material[0]=float(i);
        a.transforms[2][0]=b.transforms[2][0]=float(i+1);
        a.lights[7][25]=b.lights[7][25]=i;
        q.Queue(a,b);assert(!b.fixed_dirty);
        a.light_enable=b.light_enable=i;
        a.uc_prompt_variant=b.uc_prompt_variant=i%2;
        q.Queue(a,b);
        raw.material[3]=float(i);raw.fixed_dirty=false;
        q.Queue(raw,raw);q.Queue(a,b);
    }
    q.Drain();std::printf("PASS %u exact queue comparisons\n",checks);
    if(argc<2)return 0;
    for(unsigned m=0;m<4;++m){
        std::array<double,7> x{},y{};
        for(unsigned i=0;i<x.size();++i){
            if(i%2){x[i]=Time<baseline::Replay>(m);y[i]=Time<candidate::Replay>(m);}
            else{y[i]=Time<candidate::Replay>(m);x[i]=Time<baseline::Replay>(m);}
        }
        std::sort(x.begin(),x.end());std::sort(y.begin(),y.end());
        std::printf("mode=%u median ns/draw before=%.2f after=%.2f\n",m,x[3],y[3]);
    }
}
