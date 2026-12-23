#pragma once
#include <cstring>
#include "xbe_language.h"
#include "xbe_custom_language.h"

namespace trial_language {
// Exact labels only: unknown text and user-provided names are never rewritten.
inline const char* Ui(const char* text){
    const auto language=Active();
    if(!text||language<4)return text;
    static const struct {const char *english,*spanish;} labels[]={
#include "xbe_spanish_ui_data.inc"
    };
    if(language==4){
        for(const auto& row:labels)if(std::strcmp(text,row.english)==0)return row.spanish;
    }else for(const auto& pack:trial_custom::Packs())if(pack.id==language){
        const auto found=pack.labels.find(text);
        if(found==pack.labels.end())return text;
        if(!std::strcmp(text,"Create profile"))return found->second.c_str();
        for(const auto& row:labels)if(!std::strcmp(text,row.english))return found->second.c_str();
        break;
    }
    return text;
}
}
