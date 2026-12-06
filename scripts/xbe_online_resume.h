#pragma once
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <chrono>
namespace trial_online {
struct ResumeAccount {
    bool armed=false;char name[16]{};
    explicit ResumeAccount(const char* enabled,const char* user){
        if(enabled&&!std::strcmp(enabled,"1")&&user&&*user&&std::strlen(user)<sizeof(name)){
            std::strcpy(name,user);armed=true;
        }
    }
    static bool Readable(uint32_t p,unsigned size){return p>=0x10000&&p<=0x8000000-size;}
    static uint32_t Word(const uint8_t* base,uint32_t p){uint32_t value;std::memcpy(&value,base+p,4);return value;}
    bool Accept(const uint8_t* base,uint32_t widget,uint32_t net,
                bool (*readable)(uint32_t,uint32_t)=Readable){
        if(!armed||!base||!readable(widget,0x50)||!readable(net,4)||
           Word(base,widget)!=0x48A54C||Word(base,net)!=0x48F740||Word(base,widget+0x14)!=1)return false;
        const auto begin=Word(base,widget+0x44),end=Word(base,widget+0x48);
        const auto selected=Word(base,widget+0x24),accounts=Word(base,widget+0x28);
        if(!accounts||accounts>8||selected>=accounts||end<begin||
           end-begin!=(accounts+1)*28||!readable(begin,end-begin))return false;
        const auto row=begin+selected*28;
        const auto label=Word(base,row+0x18)<16?row+4:Word(base,row+4);
        if(!readable(label,16)||!std::memchr(base+label,0,16))return false;
        const char* found=reinterpret_cast<const char*>(base+label);
        if(std::strlen(found)!=std::strlen(name))return false;
        for(size_t i=0;name[i];++i){auto a=found[i],b=name[i];if(a>='A'&&a<='Z')a+='a'-'A';if(b>='A'&&b<='Z')b+='a'-'A';if(a!=b)return false;}
        armed=false;return true;
    }
};
inline ResumeAccount& RestartAccount(){
    static ResumeAccount value(std::getenv("UCRR_XBL_RESUME"),std::getenv("UCRR_XBL_ACCOUNT_NAME"));
    static const auto deadline=std::chrono::steady_clock::now()+std::chrono::minutes(5);
    if(std::chrono::steady_clock::now()>deadline)value.armed=false;
    return value;
}
}
