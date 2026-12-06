#pragma once
#include "xbe_coop.h"
#include "kernel/memory.h"
#include "xbe_input_memory.h"
#include <cstdint>
#include <cstring>

namespace trial_cheat_policy {
inline uint32_t Word(const uint8_t* base,uint32_t address){
    uint32_t value;std::memcpy(&value,base+address,4);return value;
}
inline bool Allowed(const uint8_t* base){
    if(trial_coop::Requested()||trial_coop::Active()||!base||
       !TrialGuestReadable(0x509a60,4))return false;
    const uint32_t game=Word(base,0x509a60);
    if(!TrialGuestReadable(game,4))return false;
    const uint32_t table=Word(base,game);
    // Same pinned Multiplayer false-return leaf used by solo wheel slow time.
    return TrialGuestReadable(table,0x24)&&Word(base,table+0x20)==0x276e0u;
}
inline uint8_t Read(const uint8_t* base,uint32_t address){
    // Mask effect reads only. Profile persistence and discovered codes stay intact.
    switch(address){
    case 0x51542b:case 0x51542c:case 0x51542d:case 0x51542f:case 0x515430:
    case 0x515433:case 0x515434:case 0x515435:case 0x515436:case 0x515437:
        if(!Allowed(base))return 0;
    }
    return base[address];
}
}
