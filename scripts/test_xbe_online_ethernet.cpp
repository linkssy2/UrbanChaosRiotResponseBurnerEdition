#include <string>
#undef NDEBUG
#include "xbe_online_ethernet.h"
#include <cassert>
#include <cstdio>
using namespace trial_ethernet;
int main(){
    const std::array<uint8_t,6> mac{{2,17,34,51,68,85}};
    std::vector<Bytes> incoming;std::vector<Datagram> outgoing;
    Bridge bridge(mac,0xc0a84d02,[&](Bytes b){incoming.push_back(std::move(b));},[&](Datagram d){outgoing.push_back(std::move(d));});
    // Hand-built ARP request, independent of response generation.
    Bytes arp(42,0);std::fill_n(arp.begin(),6,255);std::copy(mac.begin(),mac.end(),arp.begin()+6);
    Put16(arp.data()+12,0x806);Put16(arp.data()+14,1);Put16(arp.data()+16,0x800);arp[18]=6;arp[19]=4;Put16(arp.data()+20,1);
    std::copy(mac.begin(),mac.end(),arp.begin()+22);Put32(arp.data()+28,0xc0a84d02);Put32(arp.data()+38,0xc0a84d01);
    assert(bridge.Transmit(arp.data(),arp.size())&&incoming.size()==1);
    assert(Be16(incoming.back().data()+20)==2&&Be32(incoming.back().data()+28)==0xc0a84d01);
    Put32(arp.data()+38,0xc0a84d02);assert(bridge.Transmit(arp.data(),arp.size())&&incoming.size()==1);
    auto guest=[&](const Bytes& payload,uint32_t src,uint32_t dst,uint16_t sport,uint16_t dport){
        Bytes b(42+payload.size(),0);std::copy(mac.begin(),mac.end(),b.begin()+6);Put16(b.data()+12,0x800);
        auto* ip=b.data()+14;ip[0]=0x45;ip[8]=64;ip[9]=17;Put16(ip+2,uint16_t(b.size()-14));Put32(ip+12,src);Put32(ip+16,dst);
        Put16(ip+10,uint16_t(~Sum(ip,20)));auto* udp=ip+20;Put16(udp,sport);Put16(udp+2,dport);Put16(udp+4,uint16_t(payload.size()+8));
        std::copy(payload.begin(),payload.end(),b.begin()+42);return b;
    };
    auto frame=guest({1,2,3},0xc0a84d02,0x7f000001,3074,12345);
    assert(bridge.Transmit(frame.data(),frame.size())&&outgoing.size()==1);
    assert(outgoing[0].source_port==3074&&outgoing[0].destination_port==12345&&outgoing[0].payload==Bytes({1,2,3}));
    auto reply=bridge.Udp(0x7f000001,12345,3074,{4,5,6});
    assert(Sum(reply.data()+14,20)==65535&&Be32(reply.data()+30)==0xc0a84d02);
    assert(Sum(reply.data()+34,11,Sum(reply.data()+26,8)+17+11)==65535);
    for(size_t size=0;size<42;++size)assert(!bridge.Transmit(frame.data(),size));
    auto bad=frame;bad[24]^=1;assert(!bridge.Transmit(bad.data(),bad.size()));
    assert(std::string(bridge.Rejection())=="ipv4-header-checksum-protocol-or-fragment");
    bad=frame;Put16(bad.data()+40,1);assert(!bridge.Transmit(bad.data(),bad.size()));
    bad=frame;bad[6]^=2;assert(!bridge.Transmit(bad.data(),bad.size()));
    assert(outgoing.size()==1);
    Bytes dhcp(240,0);dhcp[0]=1;dhcp[1]=1;dhcp[2]=6;Put32(dhcp.data()+4,0x12345678);
    std::copy(mac.begin(),mac.end(),dhcp.begin()+28);Put32(dhcp.data()+236,0x63825363);dhcp.insert(dhcp.end(),{53,1,1,255});
    frame=guest(dhcp,0,0xffffffff,68,67);assert(bridge.Transmit(frame.data(),frame.size()));
    assert(incoming.size()==2&&incoming.back()[42]==2&&Be32(incoming.back().data()+58)==0xc0a84d02);
    assert(incoming.back()[284]==2&&Be32(incoming.back().data()+46)==0x12345678);
    dhcp[242]=3;frame=guest(dhcp,0,0xffffffff,68,67);assert(bridge.Transmit(frame.data(),frame.size()));
    assert(incoming.size()==3&&incoming.back()[284]==5);
    dhcp.pop_back();dhcp.insert(dhcp.end(),{50,4,192,168,77,3,255});
    frame=guest(dhcp,0,0xffffffff,68,67);assert(bridge.Transmit(frame.data(),frame.size())&&incoming.size()==3);
    for(size_t n=0;n<dhcp.size();++n){auto b=guest(Bytes(dhcp.begin(),dhcp.begin()+n),0,0xffffffff,68,67);bridge.Transmit(b.data(),b.size());}
    std::puts("PASS guest Ethernet: proxy ARP, address-conflict probe, DHCP offer/ack, assigned-address binding, UDP checksums and malformed frames");
}
