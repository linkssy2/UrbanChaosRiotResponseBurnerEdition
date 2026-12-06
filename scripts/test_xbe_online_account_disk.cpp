#undef NDEBUG
#include "xbe_online_account_disk.h"
#include <cassert>
#include <cstdio>
int main(){
    using namespace trial_online;
    const auto console=ParseConsole("serial=123456789012\nmac=02:11:22:33:44:55\nhdd_key=0102030405060708090a0b0c0d0e0f10\nonline_key=102030405060708090a0b0c0d0e0f001\n");
    GameAccount account;account.gamertag="Fixture";account.xuid="1234567890abcdef";
    account.user_key.fill(0x11);account.machine_key.fill(0x22);
    const auto image=AccountDisk(console,account,12345);assert(image.size()==6656);
    for(unsigned sector=9;sector<13;++sector){
        const auto* p=image.data()+sector*512;assert(Disk32(p)==0x79132568&&Disk32(p+508)==0xaa550000);
        uint64_t sum=0;for(unsigned i=0;i<512;i+=4)sum+=Disk32(p+i);
        while(sum>>32)sum=(sum&0xffffffff)+(sum>>32);assert(sum==0xffffffff);
    }
    auto record=std::array<uint8_t,108>{};std::copy_n(image.data()+12*512+12,108,record.begin());
    const auto wrapping=AccountWrappingKey(console);std::array<uint8_t,384> table{};trial_des::KeyTable(1,table.data(),wrapping.data());
    std::array<uint8_t,8> iv{};std::copy_n(image.data()+11*512+16,8,iv.begin());
    trial_des::Crypt(1,16,record.data()+0x50,record.data()+0x50,table.data(),0,iv.data());
    assert(std::equal(account.user_key.begin(),account.user_key.end(),record.begin()+0x50));
    const auto signature=AccountHmac(console.hdd_key.data(),16,record.data(),0x64);assert(std::equal(signature.begin(),signature.begin()+8,record.begin()+0x64));
    // Fixed synthetic output permits an independent Python/OpenSSL oracle; contains no real account.
    const auto digest=AccountHmac(reinterpret_cast<const uint8_t*>("fixture"),7,image.data(),image.size());
    for(auto b:digest)std::printf("%02x",b);std::puts("");
    std::puts("PASS account disk: config-sector checksums, HDD-bound user signature and 3DES unwrap");
}
