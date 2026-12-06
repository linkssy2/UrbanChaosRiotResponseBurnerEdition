#undef NDEBUG
#include "xbe_online_des.h"
#include <cassert>
#include <cstdio>
#include <string>
static std::vector<uint8_t> Hex(const char* s){
    std::vector<uint8_t> b;unsigned v;
    for(size_t i=0;i<std::strlen(s);i+=2){assert(std::sscanf(s+i,"%2x",&v)==1);b.push_back(uint8_t(v));}return b;
}
int main(){
    for(unsigned b=0;b<256;++b){uint8_t key=uint8_t(b);trial_des::Parity(&key,1);unsigned ones=0;for(unsigned v=key;v;v>>=1)ones+=v&1;assert(ones%2==1&&(key&0xfe)==(b&0xfe));}
    auto key=Hex("133457799bbcdff1"),plain=Hex("0123456789abcdef"),cipher=Hex("85e813540f0ab405");
    std::array<uint8_t,386> table;table.fill(0xa5);std::array<uint8_t,16> out{};
    trial_des::KeyTable(0,table.data()+1,key.data());assert(table[0]==0xa5&&table[129]==0xa5);
    trial_des::Crypt(0,8,out.data(),plain.data(),table.data()+1,1,nullptr);assert(!std::memcmp(out.data(),cipher.data(),8));
    trial_des::Crypt(0,8,out.data(),out.data(),table.data()+1,0,nullptr);assert(!std::memcmp(out.data(),plain.data(),8));
    key=Hex("0123456789abcdeffedcba987654321089abcdef01234567");assert(key.size()==24);
    auto iv=Hex("1234567890abcdef"),original_iv=iv;
    std::array<uint8_t,16> input{};for(unsigned i=0;i<16;++i)input[i]=uint8_t(i);
    // Independent OpenSSL 3 DES-EDE3-CBC, fixed key/IV and bytes 00..0f, no padding.
    auto expected=Hex("dab10e76a31ef60dda6931da2244e63d");
    trial_des::KeyTable(1,table.data()+1,key.data());assert(table[0]==0xa5&&table[385]==0xa5);
    auto copied=table;
    trial_des::Crypt(1,16,out.data(),input.data(),copied.data()+1,1,iv.data());assert(!std::memcmp(out.data(),expected.data(),16));assert(!std::memcmp(iv.data(),expected.data()+8,8));
    iv=original_iv;auto fragmented=input;
    trial_des::Crypt(1,8,fragmented.data(),fragmented.data(),table.data()+1,1,iv.data());
    trial_des::Crypt(1,8,fragmented.data()+8,fragmented.data()+8,table.data()+1,1,iv.data());assert(fragmented==out);
    iv=original_iv;trial_des::Crypt(1,16,out.data(),out.data(),table.data()+1,0,iv.data());assert(out==input);assert(!std::memcmp(iv.data(),expected.data()+8,8));
    const auto before=out;const auto prior_iv=iv;bool rejected=false;
    try{trial_des::Crypt(1,15,out.data(),out.data(),table.data()+1,1,iv.data());}catch(const std::invalid_argument&){rejected=true;}
    assert(rejected&&out==before&&iv==prior_iv);
    trial_des::Crypt(1,0,nullptr,nullptr,nullptr,1,iv.data());assert(iv==prior_iv);
    std::puts("PASS DES: all-byte parity, DES known answer, independent 3DES CBC, copied table, in-place, split feedback, bounds and failure preservation");
}
