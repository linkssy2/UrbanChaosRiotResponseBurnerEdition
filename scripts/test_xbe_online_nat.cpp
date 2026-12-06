#undef NDEBUG
#include "xbe_online_nat_wire.h"
#include "xbe_online_nat.h"
#include <cassert>
#include <cstdio>
#ifdef _WIN32
#include "xbe_online_nat_crypto.h"
#else
#include <openssl/evp.h>
#include <openssl/hmac.h>
namespace trial_nat {
struct Crypto {
    static std::array<uint8_t,32> Hmac(const uint8_t* key,size_t n,const uint8_t* p,size_t size){
        std::array<uint8_t,32> result{};unsigned written=0;
        assert(::HMAC(EVP_sha256(),key,int(n),p,size,result.data(),&written)&&written==32);return result;
    }
    static bool Open(const std::array<uint8_t,32>& key,const uint8_t* nonce,const uint8_t* aad,size_t aad_size,
                     const uint8_t* data,size_t size,Bytes& out){
        if(size<16)return false;
        auto* ctx=EVP_CIPHER_CTX_new();assert(ctx);int n=0,written=0;Bytes result(size);
        assert(EVP_DecryptInit_ex(ctx,EVP_aes_256_gcm(),nullptr,key.data(),nonce));
        assert(EVP_DecryptUpdate(ctx,nullptr,&n,aad,int(aad_size)));
        assert(EVP_DecryptUpdate(ctx,result.data(),&written,data,int(size-16)));
        assert(EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_SET_TAG,16,const_cast<uint8_t*>(data+size-16)));
        const bool ok=EVP_DecryptFinal_ex(ctx,result.data()+written,&n)>0;
        EVP_CIPHER_CTX_free(ctx);if(ok){result.resize(size-16);out=std::move(result);}return ok;
    }
};
}
#endif
#include "test_xbe_online_nat_vectors.h"
trial_nat::Bytes Hex(const char* s){
    trial_nat::Bytes out;while(*s){unsigned v=0;assert(std::sscanf(s,"%2x",&v)==1);out.push_back(uint8_t(v));s+=2;}return out;
}
struct TestCrypto:trial_nat::Crypto {static void Random(uint8_t* p,size_t n){for(size_t i=0;i<n;++i)p[i]=uint8_t(i);}};
int main(){
    using namespace trial_nat;using trial_peer_route::Parse;
    std::array<uint8_t,12> serial{};std::copy_n("123456789012",12,serial.begin());
    std::array<uint8_t,16> key{};for(unsigned i=0;i<16;++i)key[i]=uint8_t(i);
    const auto server=Parse("203.0.113.1:3074"),local=Parse("192.168.77.2:3074");
    {
        const auto registrations=[](const std::vector<Packet>& packets){
            return std::count_if(packets.begin(),packets.end(),[](const Packet& p){return p.bytes[5]==1;});
        };
        std::vector<Packet> replies;std::optional<Packet> game;
        Transport<TestCrypto> peer_only(serial,key,server,local);
        assert(registrations(peer_only.Tick(0))==1);
        peer_only.Receive(server,Hex(peer),1,replies,game);
        assert(peer_only.Registered()&&peer_only.PeerCount()==1);
        assert(registrations(peer_only.Tick(500))==0&&registrations(peer_only.Tick(10000))==0);
        assert(registrations(peer_only.Tick(10001))==1&&!peer_only.Registered());

        Transport<TestCrypto> renewed(serial,key,server,local);
        renewed.Tick(0);renewed.Receive(server,Hex(registered),1,replies,game);
        renewed.Receive(server,Hex(peer),9000,replies,game);
        assert(renewed.Registered()&&registrations(renewed.Tick(10001))==0);
        assert(registrations(renewed.Tick(19000))==1&&!renewed.Registered());
    }
    {
        Transport<TestCrypto> retry(serial,key,server,local);
        assert(retry.Tick(0).size()==1&&retry.Tick(499).empty());
        for(uint64_t now=500;now<=5000;now+=500)assert(retry.Tick(now).size()==1);
        assert(retry.Tick(10000).empty()&&retry.Tick(34999).empty());
        assert(retry.Tick(35000).size()==1&&retry.Tick(35500).empty());
        std::vector<Packet> replies;std::optional<Packet> game;
        retry.Receive(server,Hex(registered),35001,replies,game);
        assert(retry.Registered()&&retry.Tick(45000).empty());
        assert(retry.Tick(45001).size()==1&&!retry.Registered());
        assert(retry.Tick(45501).size()==1);
    }
    Registration<TestCrypto> registration_state(serial,key,server);
    assert(registration_state.Start(local,100)==Hex(registration));
    Grant output;assert(registration_state.Accept(server,Hex(registered),101,output)&&output.registration);
    assert(!registration_state.Accept(server,Hex(registered),102,output));
    const auto valid=Hex(peer);
    for(size_t i=0;i<valid.size();++i){auto changed=valid;changed[i]^=1;assert(!registration_state.Accept(server,changed,102,output));assert(output.registration);}
    for(const char* invalid:{bad_direction,bad_count,bad_lifetime,bad_endpoint,zero_key}){
        assert(!registration_state.Accept(server,Hex(invalid),102,output));assert(output.registration);
    }
    assert(!registration_state.Accept(Parse("203.0.113.2:3074"),valid,102,output));
    assert(!registration_state.Accept(server,valid,99,output));
    assert(!registration_state.Accept(server,valid,10100,output));
    assert(registration_state.Accept(server,valid,102,output)&&!output.registration);
    assert(output.direction==0&&output.lifetime_ms==10000&&output.candidates.size()==1&&output.candidates[0]==Parse("192.0.2.2:3074"));
    assert(output.receive_spi[0]==0x11&&output.send_spi[0]==0x44);
    assert(!registration_state.Accept(server,valid,103,output));
    Transport<TestCrypto> a(serial,key,server,local),b(serial,key,server,Parse("192.168.77.3:3074"));
    const auto endpoint_a=Parse("192.0.2.1:3074"),endpoint_b=Parse("192.0.2.2:3074");
    assert(a.Tick(0).size()==1&&b.Tick(0).size()==1);
    std::vector<Packet> replies;std::optional<Packet> delivered;
    assert(a.Receive(server,valid,1,replies,delivered));assert(b.Receive(server,Hex(opposite_peer),1,replies,delivered));
    Bytes to_b(24),to_a(24);to_b[0]=to_a[0]=4;
    std::copy_n(output.send_spi.begin(),3,to_b.begin()+1);std::copy_n(output.receive_spi.begin(),3,to_a.begin()+1);
    assert(!a.Send(server,to_b,1)&&!b.Send(server,to_a,1));
    struct Delivery {bool to_a;Packet packet;};std::vector<Delivery> pending;
    for(auto packet:a.Tick(2))if(packet.endpoint==endpoint_b)pending.push_back({false,std::move(packet)});
    for(auto packet:b.Tick(2))if(packet.endpoint==endpoint_a)pending.push_back({true,std::move(packet)});
    for(size_t i=0;i<pending.size();++i){
        assert(i<32);auto item=pending[i];replies.clear();
        (item.to_a?a:b).Receive(item.to_a?endpoint_b:endpoint_a,item.packet.bytes,3,replies,delivered);
        for(auto& reply:replies)pending.push_back({!item.to_a,std::move(reply)});
    }
    const auto direct=a.Send(server,to_b,4);assert(direct&&direct->endpoint==endpoint_b&&direct->bytes.size()==88);
    for(size_t i=0;i<direct->bytes.size();++i){auto changed=direct->bytes;changed[i]^=1;delivered.reset();b.Receive(endpoint_a,changed,5,replies,delivered);assert(!delivered);}
    delivered.reset();b.Receive(server,direct->bytes,5,replies,delivered);assert(!delivered);
    b.Receive(endpoint_a,direct->bytes,5,replies,delivered);assert(delivered&&delivered->endpoint==server&&delivered->bytes==to_b);
    delivered.reset();b.Receive(endpoint_a,direct->bytes,6,replies,delivered);assert(!delivered);
    const auto back=b.Send(server,to_a,7);assert(back&&back->endpoint==endpoint_a);
    a.Receive(endpoint_b,back->bytes,8,replies,delivered);assert(delivered&&delivered->bytes==to_a);
    a.Tick(4000);assert(!a.Send(server,to_b,4000));
    b.Tick(10001);assert(!b.Send(server,to_a,10001));
    std::puts("XNAT registration and encrypted grants: peer-grant acknowledgement, independent oracle, tamper, replay, source, nonce lifetime and semantic rejection passed");
    std::puts("Two synthetic peers: bidirectional challenge/nomination, authenticated payloads, replay rejection, direct-path loss and grant expiration passed");
}
