#undef NDEBUG
#include "xbe_online_session.h"
#include "xbe_online_account.h"
#include <cassert>
#include <cstdio>
using namespace trial_online;
int main(){
    const nlohmann::json account={{"success",true},{"gamertag","Test Player"},{"email","test@example.invalid"},
        {"xuid","1234567890abcdef"},{"user_xuid","1234567890ABCDEF"},
        {"user_client_master_key",std::string(32,'A')},{"machine_account_key",std::string(32,'b')},{"guest_ip","192.168.77.254"}};
    auto a=ParseGameAccount(account,"TEST PLAYER","test@example.invalid");assert(a.user_key[0]==0xaa);
    auto badAccount=[](const auto& j){try{ParseGameAccount(j,"Test Player","test@example.invalid");return false;}catch(const std::invalid_argument&){return true;}};
    for(auto it=account.begin();it!=account.end();++it){auto bad=account;bad.erase(it.key());assert(badAccount(bad));bad=account;bad[it.key()]=nullptr;assert(badAccount(bad));}
    for(const char* ip:{"192.168.77.0","192.168.77.1","192.168.77.255","192.168.77.02","127.0.0.1","192.168.77.2x"}){
        auto bad=account;bad["guest_ip"]=ip;assert(badAccount(bad));
    }
    for(const char* field:{"xuid","user_xuid","user_client_master_key","machine_account_key"}){
        auto bad=account;bad[field]=std::string(std::string(field)=="xuid"||std::string(field)=="user_xuid"?16:32,'0');assert(badAccount(bad));
    }
    auto mismatch=account;mismatch["gamertag"]="Someone Else";assert(badAccount(mismatch));
    mismatch=account;mismatch["email"]="someone@example.invalid";assert(badAccount(mismatch));
    nlohmann::json host={{"titleId","534300F7"},{"transport","xnet-v1"},{"role","host"},
        {"relay","relay.example.invalid:27960"},{"ticket",std::string(64,'1')},
        {"generation",std::string(32,'2')},{"xnkid",std::string(16,'3')},{"xnkey",std::string(32,'4')},{"peerXnaddr",nullptr}};
    auto parsed=ParseSession(host,"host");assert(!parsed.has_peer&&parsed.ticket[0]==0x11&&parsed.key[15]==0x44);
    auto rejects=[](const auto& j,const char* role="host"){try{ParseSession(j,role);return false;}catch(const std::invalid_argument&){return true;}};
    assert(rejects(host,"guest"));
    for(const char* field:{"titleId","transport","role","relay","ticket","generation","xnkid","xnkey"}){
        auto bad=host;bad.erase(field);assert(rejects(bad));bad=host;bad[field]=123;assert(rejects(bad));
    }
    for(const char* field:{"ticket","generation","xnkid","xnkey","peerXnaddr"}){
        auto bad=host;bad[field]="A";assert(rejects(bad));bad[field]="00";assert(rejects(bad));
    }
    auto wrong=host;wrong["titleId"]="5443000D";assert(rejects(wrong));
    wrong=host;wrong["transport"]="other";assert(rejects(wrong));
    for(const char* address:{"relay:0","relay:65536","relay:12/34","relay:1:2","https://relay:123","relay\r\n:12",":1"})assert(!RelayAddress(address));
    auto joined=host;joined["role"]="guest";joined["peerXnaddr"]=std::string(72,'5');
    parsed=ParseSession(joined,"guest");assert(parsed.has_peer&&parsed.peer[35]==0x55);
    std::puts("PASS native session: title, transport, role, relay, keys and peer validation");
}
