#include <atomic>
#include <exception>
#include "app/app.h"
#include "kernel/kernel.h"
#include "scripts/xbe_input_memory.h"
#include "xbe_language.h"
#include "xbe_custom_language.h"

uint32_t TrialLanguage=0;
namespace trial_language {
static std::atomic<uint32_t> active{0};
bool SpanishAvailable(){return trial_spanish::Available();}
bool SpanishVoicesAvailable(){return trial_spanish::VoicesAvailable();}
uint32_t Active(){return active.load();}
const std::vector<Choice>& Choices(){
    static const auto choices=[]{
        std::vector<Choice> rows;
        for(uint32_t i=0;i<Count;++i)rows.push_back({i,Names[i]});
        for(const auto& pack:trial_custom::Packs())
            rows.push_back({pack.id,trial_custom::Lower(pack.folder)=="pt-br"?"Portugu\xc3\xaas (Brasil)":pack.folder});
        return rows;
    }();
    return choices;
}
std::string Override(std::string name){return trial_custom::Override(Active(),std::move(name));}
static bool Available(uint32_t language){
    if(language<Count)return language!=4||SpanishAvailable();
    for(const auto& pack:trial_custom::Packs())if(language==pack.id)return true;
    return false;
}
uint32_t XboxLanguage(){
    // Original16C50 maps Xbox1/4/6/3 to title0/1/2/3 respectively.
    static constexpr uint32_t ids[]={1,4,6,3};
    const auto language=Active();
    return language<4?ids[language]:1;
}
uint32_t Snapshot(){
    std::lock_guard lock(app::UiLock());
    return Available(TrialLanguage)?TrialLanguage:0;
}
void Initialize(){
    std::lock_guard lock(app::UiLock());
    if(!Available(TrialLanguage))TrialLanguage=0;
    active=TrialLanguage;
}
bool PendingRestart(){return Snapshot()!=Active();}
bool Apply(uint32_t language,std::string& message){
    std::lock_guard lock(app::UiLock());
    if(!Available(language)){message=language==4?"Prepare the bundled Spanish text in Setup, then restart the game.":"That language is not available.";return false;}
    const uint32_t previous=TrialLanguage;
    if(language!=previous){
        TrialLanguage=language;
        try {app::Save();} // existing private atomic replace; no live bank reload
        catch(const std::exception& e){
            TrialLanguage=previous;
            message=std::string("Could not save the language: ")+e.what();return false;
        }
        catch(...){TrialLanguage=previous;message="Could not save the language.";return false;}
    }
    message=language==Active()?"Language saved.":"Language saved. Restart the game to use it.";
    return true;
}
}

void TrialLanguageStartup(const X86Context& ctx,uint8_t* base){
    if(!base||!TrialGuestReadable(ctx.esp,4)||!TrialGuestReadable(0x5096e0,4)||
       !TrialGuestReadable(ctx.ecx,0x2c))return;
    auto read=[&](uint32_t at){uint32_t v;std::memcpy(&v,base+at,4);return v;};
    if(read(ctx.esp)!=0x16eef||read(0x5096e0)!=ctx.ecx||read(ctx.ecx+0x28)!=0xffffffff)return;
    // Retail16C00 admits non-English only on PAL. This PC setting supplies the
    // same cached title index at its one constructor boundary, leaving video
    // standard, authored bank/voice selection and the original cached path intact.
    // Spanish and custom packs replace the English text bank, retaining its audio.
    const uint32_t language=trial_language::Active(),value=language<4?language:0;
    std::memcpy(base+ctx.ecx+0x28,&value,4);
}
