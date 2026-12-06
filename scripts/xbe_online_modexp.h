#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace trial_modexp {
constexpr unsigned MaxWords=128;
using Number=std::array<uint32_t,MaxWords>;
// Inputs to Add are reduced. Carry participates in the conditional subtraction.
inline void Add(Number& out,const Number& a,const Number& b,const Number& modulus,unsigned n){
    Number sum,difference;uint64_t carry=0,borrow=0;
    for(unsigned i=0;i<n;++i){const uint64_t v=uint64_t(a[i])+b[i]+carry;sum[i]=uint32_t(v);carry=v>>32;}
    for(unsigned i=0;i<n;++i){const uint64_t sub=uint64_t(modulus[i])+borrow;difference[i]=uint32_t(uint64_t(sum[i])-sub);borrow=uint64_t(sum[i])<sub;}
    const uint32_t mask=0u-uint32_t(carry||!borrow);
    for(unsigned i=0;i<n;++i)out[i]=(difference[i]&mask)|(sum[i]&~mask);
}
inline Number Multiply(const Number& a,const Number& b,const Number& modulus,unsigned n){
    Number result{},selected{};
    for(unsigned bit=n*32;bit-->0;){
        Add(result,result,result,modulus,n);
        const uint32_t mask=0u-((b[bit/32]>>(bit%32))&1u);
        for(unsigned i=0;i<n;++i)selected[i]=a[i]&mask;
        Add(result,result,selected,modulus,n);
    }
    return result;
}
// Xbox operands are little-endian DWORD arrays: A = B^C mod D.
// Fixed limb/bit loops avoid branching on exponent bits. No heap dependency.
inline bool Calculate(void* output,const void* input,const void* exponent,const void* divisor,unsigned n){
    if(!n||n>MaxWords||!output||!input||!exponent||!divisor)return false;
    Number base{},power{},modulus{},value{},one{},result{};
    std::memcpy(base.data(),input,n*4);std::memcpy(power.data(),exponent,n*4);std::memcpy(modulus.data(),divisor,n*4);
    uint32_t any=0;for(unsigned i=0;i<n;++i)any|=modulus[i];if(!any)return false;
    one[0]=1;Number zero{};Add(one,one,zero,modulus,n);result=one;
    // Reduce an arbitrary base, including bases wider than a leading-zero modulus.
    for(unsigned bit=n*32;bit-->0;){
        Add(value,value,value,modulus,n);Number selected{};
        const uint32_t mask=0u-((base[bit/32]>>(bit%32))&1u);
        for(unsigned i=0;i<n;++i)selected[i]=one[i]&mask;
        Add(value,value,selected,modulus,n);
    }
    for(unsigned bit=n*32;bit-->0;){
        result=Multiply(result,result,modulus,n);
        const auto product=Multiply(result,value,modulus,n);
        const uint32_t mask=0u-((power[bit/32]>>(bit%32))&1u);
        for(unsigned i=0;i<n;++i)result[i]=(product[i]&mask)|(result[i]&~mask);
    }
    std::memcpy(output,result.data(),n*4);return true;
}
}
