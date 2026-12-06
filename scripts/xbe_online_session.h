#pragma once
#include "xbe_online_json.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace trial_online {
// Service credentials and session keys never belong in the Guide's View snapshot.
struct NativeSession {
    std::string relay,role;
    std::array<uint8_t,32> ticket{};
    std::array<uint8_t,16> generation{},key{};
    std::array<uint8_t,8> kid{};
    std::array<uint8_t,36> peer{};
    bool has_peer=false;
};
inline std::string SessionText(const nlohmann::json& value,const char* name,size_t limit){
    const auto field=value.find(name);
    if(field==value.end()||!field->is_string())throw std::invalid_argument("Missing session field");
    auto text=field->get<std::string>();
    if(text.empty()||text.size()>limit||text.find('\0')!=std::string::npos)throw std::invalid_argument("Invalid session field");
    return text;
}
template<size_t N> inline std::array<uint8_t,N> SessionHex(const nlohmann::json& value,const char* name){
    const auto text=SessionText(value,name,N*2);
    if(text.size()!=N*2||!std::all_of(text.begin(),text.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');}))
        throw std::invalid_argument("Invalid session key encoding");
    std::array<uint8_t,N> bytes{};
    auto nibble=[](char c){return c<='9'?c-'0':c-'a'+10;};
    for(size_t i=0;i<N;++i)bytes[i]=uint8_t(nibble(text[i*2])*16+nibble(text[i*2+1]));
    return bytes;
}
inline bool RelayAddress(const std::string& relay){
    const auto colon=relay.find(':');
    if(colon==std::string::npos||colon==0||colon>253||relay.size()-colon<2||relay.size()-colon>6)return false;
    if(!std::all_of(relay.begin(),relay.begin()+colon,[](unsigned char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-';}))return false;
    unsigned port=0;
    for(size_t i=colon+1;i<relay.size();++i){if(relay[i]<'0'||relay[i]>'9')return false;port=port*10+unsigned(relay[i]-'0');}
    return port>0&&port<=65535;
}
inline NativeSession ParseSession(const nlohmann::json& value,const std::string& expected_role){
    if(expected_role!="host"&&expected_role!="guest")throw std::invalid_argument("Invalid local session role");
    if(!value.is_object()||SessionText(value,"titleId",8)!="534300F7"||SessionText(value,"transport",16)!="xnet-v1")
        throw std::invalid_argument("Session belongs to another game or transport");
    NativeSession session;
    session.role=SessionText(value,"role",5);
    if(session.role!=expected_role)throw std::invalid_argument("Session role changed");
    session.relay=SessionText(value,"relay",259);
    if(!RelayAddress(session.relay))throw std::invalid_argument("Invalid relay address");
    session.ticket=SessionHex<32>(value,"ticket");
    session.generation=SessionHex<16>(value,"generation");
    session.kid=SessionHex<8>(value,"xnkid");
    session.key=SessionHex<16>(value,"xnkey");
    const auto peer=value.find("peerXnaddr");
    if(peer!=value.end()&&!peer->is_null()){
        session.peer=SessionHex<36>(value,"peerXnaddr");session.has_peer=true;
    }
    return session;
}
}
