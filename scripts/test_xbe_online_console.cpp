#undef NDEBUG
#include "xbe_online_console.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
std::array<uint8_t,8192> ram{};
namespace mem {bool IsCommitted(uint32_t address){return address<ram.size();}}
void* HostPtr(uint32_t address){assert(address<ram.size());return ram.data()+address;}
void W32(uint32_t address,uint32_t value){std::memcpy(HostPtr(address),&value,4);}
uint32_t R32(uint32_t address){uint32_t v;std::memcpy(&v,HostPtr(address),4);return v;}
uint32_t DataAddress(uint32_t ordinal){assert(ordinal==323);return 128;}
uint32_t VideoFlags(){return 0x90000;}
namespace trial_language {uint32_t XboxLanguage(){return 1;}}
constexpr uint32_t kSuccess=0,kInvalidParameter=0xc000000d,kBufferTooSmall=0xc0000023;
#define LOG_FIRST(...) ((void)0)
#define KERNEL_EXPORT(ord,name,count) uint32_t name(std::array<uint32_t,count> a)
// EMITTED_CONSOLE_HELPERS
// EMITTED_CONSOLE_QUERY
int main(){
    using namespace trial_online;
    const std::string profile="serial=123456789012\r\nmac=02:11:22:33:44:55\r\nhdd_key=0102030405060708090a0b0c0d0e0f10\r\nonline_key=102030405060708090a0b0c0d0e0f001\r\n";
    const auto identity=ParseConsole(profile);
    assert(identity.mac[0]==2&&identity.hdd_key[15]==16);
    assert(identity.ProvisionFields()["serial_number"]=="123456789012");
    auto reject=[](const std::string& s){try{ParseConsole(s);return false;}catch(const std::invalid_argument&){return true;}};
    assert(reject(profile+"serial=123456789012\n"));assert(reject(profile+std::string(1,'\0')));
    assert(reject(std::string(16385,'a')));
    for(const auto& change:std::array<std::pair<std::string,std::string>,5>{{{"02:11","01:11"},{"02:11","02-11"},{"123456789012","123"},{"01020304","zz020304"},{"online_key=","missing_key="}}}){
        auto bad=profile;bad.replace(bad.find(change.first),change.first.size(),change.second);assert(reject(bad));
    }
    assert(!LoadConsole({}));bool bad_path=false;
    try{LoadConsole("relative-console.txt");}catch(const std::invalid_argument&){bad_path=true;}assert(bad_path);
    const auto path=std::filesystem::temp_directory_path()/("ucrr-console-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".txt");
    assert(!std::filesystem::exists(path));{std::ofstream file(path,std::ios::binary);file<<profile;assert(file.good());}
#ifdef _WIN32
    assert(_putenv_s("UCRR_XBL_CONSOLE_FILE",path.string().c_str())==0);
#else
    assert(setenv("UCRR_XBL_CONSOLE_FILE",path.string().c_str(),1)==0);
#endif
    assert(RuntimeConsole());ram.fill(0xa5);InitOnlineConsole();
    assert(!std::memcmp(HostPtr(128),identity.hdd_key.data(),16)&&ram[127]==0xa5&&ram[144]==0xa5);
    for(uint32_t index:{0x100u,0x101u,0x102u}){
        const uint32_t size=index==0x100?12:index==0x101?6:16;
        ram.fill(0xa5);assert(ExQueryNonVolatileSetting({index,32,256,size,36})==0);
        assert(R32(32)==3&&R32(36)==size&&ram[255]==0xa5&&ram[256+size]==0xa5);
        const auto* bytes=index==0x100?identity.serial.data():index==0x101?identity.mac.data():identity.online_key.data();
        assert(!std::memcmp(HostPtr(256),bytes,size));
        ram.fill(0xa5);assert(ExQueryNonVolatileSetting({index,32,256,size-1,36})==kBufferTooSmall&&ram[256]==0xa5);
        assert(ExQueryNonVolatileSetting({index,32,0xfffffff8,size,36})==kInvalidParameter);
        assert(ExQueryNonVolatileSetting({index,32,8190,size,36})==kInvalidParameter);
    }
    ram.fill(0xa5);assert(ExQueryNonVolatileSetting({0xffff,32,512,512,36})==0);
    assert(R32(36)==256&&ram[768]==0xa5);
    assert(!std::memcmp(HostPtr(512+0x34),identity.serial.data(),12));
    assert(!std::memcmp(HostPtr(512+0x40),identity.mac.data(),6));
    assert(!std::memcmp(HostPtr(512+0x48),identity.online_key.data(),16));
    uint64_t sum=0;for(uint32_t i=0x30;i<0x60;i+=4)sum+=R32(512+i);
    while(sum>>32)sum=(sum&0xffffffff)+(sum>>32);assert(sum==0xffffffff);
    assert(ExQueryNonVolatileSetting({7,32,256,4,36})==0&&R32(256)==1);
    assert(std::filesystem::remove(path)); // Only this newly created synthetic file.
    std::puts("PASS console identity: strict profile, private Guide fields, HDD key, actual EEPROM export, bounds and factory checksum");
}
