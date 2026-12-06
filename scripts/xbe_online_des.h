#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>
#include <climits>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>

namespace trial_des {
inline void Parity(uint8_t* key,size_t size){
    for(size_t i=0;i<size;++i){
        unsigned b=key[i]&0xfe,ones=0;
        for(unsigned v=b;v;v>>=1)ones+=v&1;
        key[i]=uint8_t(b|((ones&1)^1));
    }
}
// Title-local HLE table: callers pass it only to the paired kernel exports.
// Not a byte-compatible retail DES schedule; do not expose it to inline DES code.
inline void KeyTable(unsigned cipher,void* table,const void* key){
    std::array<uint8_t,24> copy{};
    std::memcpy(copy.data(),key,cipher?24:8);
    std::memset(table,0,cipher?384:128);
    auto p=static_cast<uint8_t*>(table);
    std::memcpy(p,"UCD1",4);p[4]=cipher?24:8;
    std::memcpy(p+8,copy.data(),p[4]);
    SecureZeroMemory(copy.data(),copy.size());
}
inline void Check(NTSTATUS status){if(status<0)throw std::runtime_error("Xbox DES provider failed");}
inline void Crypt(unsigned cipher,size_t size,void* output,const void* input,const void* table,unsigned encrypt,uint8_t* feedback){
    if(size%8||size>ULONG_MAX)throw std::invalid_argument("Invalid Xbox DES block length");
    if(!size)return;
    const auto p=static_cast<const uint8_t*>(table);
    if(std::memcmp(p,"UCD1",4)||p[4]!=(cipher?24:8))throw std::invalid_argument("Uninitialized Xbox DES table");
    struct Algorithm {BCRYPT_ALG_HANDLE h=nullptr;~Algorithm(){if(h)BCryptCloseAlgorithmProvider(h,0);}} algorithm;
    struct Key {BCRYPT_KEY_HANDLE h=nullptr;~Key(){if(h)BCryptDestroyKey(h);}};
    Check(BCryptOpenAlgorithmProvider(&algorithm.h,cipher?BCRYPT_3DES_ALGORITHM:BCRYPT_DES_ALGORITHM,nullptr,0));
    const wchar_t* mode=feedback?BCRYPT_CHAIN_MODE_CBC:BCRYPT_CHAIN_MODE_ECB;
    Check(BCryptSetProperty(algorithm.h,BCRYPT_CHAINING_MODE,reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(mode)),ULONG((wcslen(mode)+1)*sizeof(wchar_t)),0));
    ULONG object_size=0,written=0;
    Check(BCryptGetProperty(algorithm.h,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&object_size),sizeof object_size,&written,0));
    std::vector<uint8_t> object(object_size);Key key;
    Check(BCryptGenerateSymmetricKey(algorithm.h,&key.h,object.data(),object_size,const_cast<PUCHAR>(p+8),p[4],0));
    std::array<uint8_t,8> iv{},last{};
    if(feedback){std::memcpy(iv.data(),feedback,8);std::memcpy(last.data(),static_cast<const uint8_t*>(input)+size-8,8);}
    // Stage the result so failure cannot publish plaintext or partially update feedback.
    std::vector<uint8_t> result(size);
    auto operation=encrypt?BCryptEncrypt:BCryptDecrypt;
    Check(operation(key.h,const_cast<PUCHAR>(static_cast<const uint8_t*>(input)),ULONG(size),nullptr,
                    feedback?iv.data():nullptr,feedback?8:0,result.data(),ULONG(size),&written,0));
    if(written!=size)throw std::runtime_error("Incomplete Xbox DES output");
    if(feedback){if(encrypt)std::memcpy(last.data(),result.data()+size-8,8);std::memcpy(feedback,last.data(),8);}
    std::memmove(output,result.data(),size);
    SecureZeroMemory(result.data(),result.size());
}
}
