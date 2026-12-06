#undef NDEBUG
#include "xbe_online_net_diagnostics.h"
#include <cassert>
#include <cstring>
#include <cstdio>
int main(){
    using D=trial_guest_net::Diagnostics;
    D off(false);off.Reset(0);off.Registration(0);off.Error(D::ReceiveError,10054);
    assert(!off.Poll(20000,false,0,0,4));
    D on(true);on.Reset(100);on.Registration(100);on.Add(D::UdpSent);
    auto line=on.Poll(100,false,0,0,0);assert(line&&std::strstr(line,"nat_registration_tx=1")&&std::strstr(line,"registration_timeout=0"));
    assert(!on.Poll(10099,false,0,0,0));
    on.Registration(500);line=on.Poll(10100,false,0,0,0);assert(line&&std::strstr(line,"registration_timeout=1"));
    assert(!on.Poll(10101,false,0,0,0));
    line=on.Poll(10102,true,1,1,0);assert(line&&std::strstr(line,"registered=1 peers=1 direct=1")&&std::strstr(line,"registration_timeout=0"));
    on.Registration(20102);line=on.Poll(20102,false,1,1,0);assert(line&&std::strstr(line,"registration_timeout=0"));
    on.Error(D::ReceiveError,10054);on.Add(D::RelayedSent);
    line=on.Poll(30102,false,1,0,3);assert(line&&std::strstr(line,"receive_errors=1")&&std::strstr(line,"last_socket_error=10054")&&std::strstr(line,"relay_fallback_tx=1")&&std::strstr(line,"queue_drops=3"));
    on.Reset(40000);line=on.Poll(40000,false,0,0,0);assert(line&&std::strstr(line,"nat_registration_tx=0")&&std::strstr(line,"receive_errors=0"));
    unsigned emitted=6;for(unsigned i=1;i<4000;++i)if(on.Poll(40000+uint64_t(i)*10000,false,0,0,0))++emitted;
    assert(emitted==3600);on.Reset(50000000);assert(!on.Poll(50000000,false,0,0,0));
    std::puts("PASS opt-in network diagnostics: off, retry timeout, acknowledgement/renewal, state changes, errors, reset and process cap");
}
