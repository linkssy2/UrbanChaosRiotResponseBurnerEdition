#pragma once
#include "hybrid_frontend_guest.h"
#include <cstring>

// Retail 2562D0 constructs these eight Live rows (System Link has three).
// Submit only identities captured from the current original screen.
inline bool TrialOnlineHub(const UcHybridFrontendSnapshot& s){
    if(s.kind!=UC_HF_LIST||s.count!=8||s.selected>=8||!s.epoch||!s.owner||!s.screen||
       (s.source_kind&UC_HF_TRANSITION))return false;
    const char* names[]={"XBoxTRC-QuickGame-1","XBoxTRC-FindGame-1","NewFrontEnd-HostGame-10","NewFrontEnd-Friends-1"};
    const uint32_t callbacks[]={0x2561D0,0x2560D0,0x255C40,0x254ED0};
    for(unsigned i=0;i<4;++i)if(!s.rows[i].row||s.rows[i].table!=0x487608||
        s.rows[i].callback!=callbacks[i]||std::strcmp(s.rows[i].label,names[i]))return false;
    return true;
}
inline bool TrialSystemLinkHub(const UcHybridFrontendSnapshot& s){
    if(s.kind!=UC_HF_LIST||s.count!=3||s.selected>=3||!s.epoch||!s.owner||!s.screen||
       (s.source_kind&UC_HF_TRANSITION))return false;
    const char* names[]={"NewFrontEnd-FindGame-1","NewFrontEnd-HostGame-10","NewFrontEnd-Options-1"};
    const uint32_t callbacks[]={0x2560D0,0x255C40,0x255570};
    for(unsigned i=0;i<3;++i)if(!s.rows[i].row||s.rows[i].table!=0x487608||
        s.rows[i].callback!=callbacks[i]||std::strcmp(s.rows[i].label,names[i]))return false;
    return true;
}
inline bool TrialMultiplayerHub(const UcHybridFrontendSnapshot& s){
    if(TrialSystemLinkHub(s))return true;
    if(!TrialOnlineHub(s))return false;
    const char* names[]={"NewFrontEnd-Recent-1","NewFrontEnd-Options-1","NewFrontEnd-Rankings-1"};
    const uint32_t callbacks[]={0x254F20,0x255570,0x254F70,0x271A20};
    for(unsigned i=4;i<8;++i)if(!s.rows[i].row||s.rows[i].table!=0x487608||
        s.rows[i].callback!=callbacks[i-4]||!s.rows[i].label[0]||
        (i<7&&std::strcmp(s.rows[i].label,names[i-4])))return false;
    // 1F92B0 localizes the original Sign Out row before constructing it.
    return true;
}
inline bool TrialMultiplayerSetup(const UcHybridFrontendSnapshot& s){
    if(s.kind!=UC_HF_LIST||s.count<3||s.count>5||s.selected>=s.count||!s.epoch||!s.owner||!s.screen||
       !s.back_action||(s.source_kind&UC_HF_TRANSITION))return false;
    const char* names[]={nullptr,"Multiplayer-Help-5","NewFrontEnd-FriendlyFire-1","NewFrontEnd-MaxPlayers-1","NewFrontEnd-PrivateSlots-1"};
    for(unsigned i=0;i<s.count;++i){
        const auto& row=s.rows[i];
        if(!row.row||row.table!=(i==1||i==2?0x487684u:0x487730u)||!row.callback||row.callback==0xffffffffu||
           (row.actions&(UC_HF_ROW_LEFT|UC_HF_ROW_RIGHT))!=(UC_HF_ROW_LEFT|UC_HF_ROW_RIGHT))return false;
        if(i?std::strcmp(row.label,names[i]):
           std::strcmp(row.label,"NewFrontEnd-TimeBias-1")&&std::strcmp(row.label,"NewFrontEnd-TimeLimit-1")&&
           std::strcmp(row.label,"NewFrontEnd-TimeLimit-3"))return false;
    }
    return true;
}
// Each retail context supplies its own return callback; never call the hub's
// Friends handler from a running match or construct a replacement session.
inline int TrialOnlineFriendsIndex(const UcHybridFrontendSnapshot& s){
    if(TrialOnlineHub(s))return 3;
    if(s.kind!=UC_HF_LIST||s.count<2||s.count>16||s.selected>=s.count||!s.epoch||!s.owner||!s.screen||
       (s.source_kind&UC_HF_TRANSITION))return -1;
    for(unsigned i=0;i+1<s.count;++i){
        const auto& f=s.rows[i];const auto& r=s.rows[i+1];
        if(!f.row||!r.row||f.table!=0x487608||r.table!=0x487608||
           std::strcmp(f.label,"NewFrontEnd-Friends-1")||std::strcmp(r.label,"NewFrontEnd-Recent-1"))continue;
        if((f.callback==0x277220&&r.callback==0x27A0F0)||
           (f.callback==0x277240&&r.callback==0x27A110)||
           (f.callback==0x277280&&r.callback==0x27A150))return int(i);
    }
    return -1;
}
inline bool TrialOnlineMenu(const UcHybridFrontendSnapshot& s){return TrialOnlineHub(s)||TrialOnlineFriendsIndex(s)>=0;}
