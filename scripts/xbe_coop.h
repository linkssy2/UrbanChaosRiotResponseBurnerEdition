#ifndef UCRR_XBE_COOP_H
#define UCRR_XBE_COOP_H
#include <atomic>
#include <iterator>

// Host requests cross to the guest only at the campaign's player startup.
// Physical controller routing changes only after that startup succeeds.
namespace trial_coop {
inline std::atomic<bool> requested=false,active=false,available=false;
// The selector owns the layout until deployment. Keep it across level reloads
// and unplug events so the remaining controller never changes players.
struct Layout {
    // -1 is the shared keyboard and mouse. 0 and 1 are physical SDL slots.
    int first=-1,second=0;
    constexpr int Port(unsigned player)const{return player==0?first:player==1?second:-2;}
    constexpr bool Valid()const{return first>=-1&&first<=1&&second>=-1&&second<=1&&first!=second;}
    constexpr int KeyboardPlayer()const{return first==-1?0:second==-1?1:-1;}
};
inline std::atomic<Layout> layout{Layout{}};
inline int Port(unsigned player){return layout.load().Port(player);}
inline bool Keyboard(unsigned player){return Port(player)==-1;}
inline int KeyboardPlayer(){return layout.load().KeyboardPlayer();}
inline bool TwoPads(){return KeyboardPlayer()<0;}
inline unsigned LeadPad(){
    const Layout selected=layout.load();
    return unsigned(selected.first<0?selected.second:selected.first);
}
enum class Character:unsigned {TZero,Avenger,Banger,Magnum,Prophet};
struct Skin {const char* label;const char* model;const char* archive;bool burner_arms;};
#include "xbe_coop_skins.h"
inline constexpr unsigned FirstSkin=unsigned(Character::Prophet)+1;
inline constexpr unsigned CharacterCount=FirstSkin+std::size(Skins);
inline const char* CharacterName(unsigned value){
    constexpr const char* names[]={"T-Zero","Avenger","Banger","Magnum","Prophet"};
    static_assert(std::size(names)==FirstSkin);
    return value<FirstSkin?names[value]:value<CharacterCount?Skins[value-FirstSkin].label:"";
}
inline std::atomic<Character> characters[2]{Character::TZero,Character::TZero};
inline std::atomic<bool> resources_ready=false,resource_failure=false;
inline bool Requested(){return requested.load();}
inline bool Active(){return active.load();}
inline bool Available(){return available.load();}
inline void SetAvailable(bool value){available=value;}
inline Character Selected(unsigned slot){return slot<2?characters[slot].load():Character::TZero;}
inline bool ResourcesReady(){return resources_ready.load();}
inline void ResourcesReady(bool value){resources_ready=value;}
inline bool ResourceFailure(){return resource_failure.load();}
inline void SetResourceFailure(bool value){resource_failure=value;}
inline bool Request(Character first,Character second,Layout devices){
    if(!devices.Valid()||Requested()||Active()||unsigned(first)>=CharacterCount||unsigned(second)>=CharacterCount)return false;
    characters[0]=first;characters[1]=second;layout=devices;requested=true;return true;
}
inline bool Request(Character first=Character::TZero,Character second=Character::TZero,bool pair=false){
    return Request(first,second,pair?Layout{0,1}:Layout{});
}
inline void SetActive(bool value){active=value;}
inline void Reset(){active=false;layout=Layout{};requested=false;resources_ready=false;resource_failure=false;}
}
#endif
