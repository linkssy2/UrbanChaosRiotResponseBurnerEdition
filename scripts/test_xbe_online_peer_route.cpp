#undef NDEBUG
#include "xbe_online_peer_route.h"
#include <cassert>
#include <cstdio>
int main(){
    using namespace trial_peer_route;
    const auto server=Parse("203.0.113.1:3074"),peer=Parse("192.0.2.2:3074");
    for(const char* invalid:{"","1.2.3:4","1.2.3.4:0","1.2.3.4:65536","01.2.3.4:4","1.2.3.4:4x","224.1.1.1:3","0.1.2.3:4"}){
        bool rejected=false;try{Parse(invalid);}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
    }
    std::array<uint8_t,24> data{};data[0]=0x14;
    std::array<uint8_t,8> setup{};setup[5]=0x58;
    auto probe=setup;probe[4]=6;
    Relay route(server);
    auto r=route.Send(3074,peer,probe.data(),probe.size(),0);assert(r.count==2&&r.endpoints[0]==peer&&r.endpoints[1]==server);
    r=route.Send(3074,peer,setup.data(),setup.size(),100);assert(r.count==1&&r.endpoints[0]==peer);
    r=route.Send(3074,peer,data.data(),data.size(),1599);assert(r.endpoints[0]==peer);
    r=route.Send(3074,peer,data.data(),data.size(),1600);assert(r.count==1&&r.endpoints[0]==server);
    assert(route.Send(88,peer,data.data(),24,9000).endpoints[0]==peer);
    assert(route.Send(3074,server,probe.data(),8,9000).count==1);
    route.Reset();route.Send(3074,peer,setup.data(),8,0);
    route.Receive(3074,server,data.data(),24,100); // Relay traffic cannot confirm direct connectivity.
    assert(route.Send(3074,peer,data.data(),24,1500).endpoints[0]==server);
    route.Reset();route.Send(3074,peer,setup.data(),8,0);
    route.Receive(3074,peer,data.data(),23,100); // Too short to complete a pending handshake.
    assert(route.Send(3074,peer,data.data(),24,1500).endpoints[0]==server);
    route.Reset();route.Send(3074,peer,setup.data(),8,0);
    route.Receive(3074,peer,data.data(),24,100);
    assert(route.Send(3074,peer,data.data(),24,9000).endpoints[0]==peer);
    route.Reset();assert(route.Send(3074,peer,probe.data(),8,10000).count==2);
    Relay disabled;assert(disabled.Send(3074,peer,probe.data(),8,0).count==1);
    for(unsigned n=0;n<8;++n){route.Reset();assert(route.Send(3074,peer,nullptr,0,0).count==1);route.Receive(3074,server,setup.data(),n,1);}
    std::puts("Relay endpoint selection, timeout, source isolation and reset passed");
}
