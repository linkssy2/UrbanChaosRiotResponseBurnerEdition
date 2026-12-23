#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <map>
#include <sstream>
#include "xbe_spanish.h"

namespace trial_custom {
namespace fs=std::filesystem;
inline std::string Lower(std::string text){
    for(auto& c:text)if(c>='A'&&c<='Z')c+='a'-'A';
    return text;
}
// Keep the portable setting stable when a different pack is added or removed.
// Setup writes the same ID for the ASCII folder name, independent of casing.
inline uint32_t Id(std::string folder){
    if(folder.size()<2||folder.size()>32)return 0;
    folder=Lower(std::move(folder));
    uint32_t hash=2166136261u;
    for(const auto c:folder){
        if(!(c>='a'&&c<='z')&&!(c>='0'&&c<='9')&&c!='-'&&c!='_')return 0;
        hash=(hash^uint32_t(c))*16777619u;
    }
    if(folder[0]<'a'||folder[0]>'z'||folder=="es-zarf"||folder=="es-voices"||
       folder=="con"||folder=="prn"||folder=="aux"||folder=="nul"||
       (folder.size()==4&&(folder.starts_with("com")||folder.starts_with("lpt"))&&folder[3]>='1'&&folder[3]<='9'))return 0;
    return (hash&0x3fffffffu)|0x40000000u;
}
inline constexpr std::array<const char*,27> Archives={
    "1-01.ent","2-01.ent","3-01.ent","4-01.ent","5-01.ent","6-01.ent","8-01.ent","9-01.ent",
    "11-01.ent","12-01.ent","13-01.ent","21-01.ent","22-01.ent","23-01.ent","24-01.ent",
    "25-01.ent","26-01.ent","40-01.ent","41-01.ent","42-01.ent","43-01.ent","44-01.ent",
    "45-01.ent","46-01.ent","47-01.ent","48-01.ent","99-01.ent"};
inline bool Plain(const fs::path& path,bool directory){
    const auto flags=GetFileAttributesW(path.c_str());
    if(flags==INVALID_FILE_ATTRIBUTES||(flags&FILE_ATTRIBUTE_REPARSE_POINT)||
       bool(flags&FILE_ATTRIBUTE_DIRECTORY)!=directory)return false;
    std::error_code ec;
    return directory||(fs::is_regular_file(path,ec)&&!ec&&fs::hard_link_count(path,ec)==1&&!ec);
}
inline bool Text(const fs::path& path,std::ifstream& file){
    std::error_code ec;
    if(!Plain(path,false)||fs::file_size(path,ec)>8192||ec)return false;
    file.open(path,std::ios::binary);
    return file.good();
}
struct Pack {
    uint32_t id;
    std::string folder;
    bool built;
    std::array<uint32_t,Archives.size()> sizes{};
    std::map<std::string,std::string,std::less<>> labels;
    void LoadLabels(){
        const auto path=fs::path("translations")/(".custom-ui-"+std::to_string(id)+".txt");
        std::error_code ec;
        if(!Plain(path,false)||fs::file_size(path,ec)>512*1024||ec)return;
        std::ifstream input(path,std::ios::binary);
        decltype(labels) parsed;
        std::string line;
        while(std::getline(input,line)){
            const auto split=line.find('\t');
            if(split==std::string::npos||!split||split+1==line.size()||line.size()>2049||
               line.find('\t',split+1)!=std::string::npos||line.find('\0')!=std::string::npos||
               parsed.size()>=2048||!parsed.emplace(line.substr(0,split),line.substr(split+1)).second)return;
        }
        if(input.eof())labels.swap(parsed);
    }
    fs::path Root()const{
        const fs::path root="translations";
        if(!Plain(root,true)||!Plain(root/folder,true))return {};
        if(!built)return root/folder;
        const auto generated=root/folder/".generated";
        return Plain(generated,true)?generated:fs::path{};
    }
    bool Load(){
        const auto root=Root();
        std::ifstream manifest;
        if(root.empty()||!Text(root/"manifest.txt",manifest))return false;
        std::string line;
        for(size_t i=0;i<Archives.size();++i){
            if(!std::getline(manifest,line))return false;
            if(!i&&line.starts_with("\xef\xbb\xbf"))line.erase(0,3);
            std::istringstream row(line);
            std::string name,number,extra;
            if(!(row>>name>>number)||row>>extra)return false;
            const auto it=std::find(Archives.begin(),Archives.end(),name);
            if(it==Archives.end())return false;
            auto& size=sizes[it-Archives.begin()];
            if(size)return false;
            const auto end=number.data()+number.size();
            const auto parsed=std::from_chars(number.data(),end,size);
            std::error_code ec;
            if(parsed.ec!=std::errc{}||parsed.ptr!=end||size<=200||size>64*1024*1024||
               !Plain(root/name,false)||fs::file_size(root/name,ec)!=size||ec)return false;
        }
        while(std::getline(manifest,line))if(line.find_first_not_of(" \t\r")!=std::string::npos)return false;
        return manifest.eof();
    }
};
inline std::vector<Pack> Read(){
    std::ifstream index;
    if(!Plain("translations",true)||!Text("translations/.custom-languages.txt",index))return {};
    std::vector<Pack> result;
    std::string line;
    while(std::getline(index,line)){
        std::istringstream row(line);
        std::string number,folder,source,extra;
        if(result.size()>=64||!(row>>number>>folder>>source)||row>>extra||
           (source!="raw"&&source!="built"))return {};
        const auto id=Id(folder);
        if(!id||number!=std::to_string(id))return {};
        for(const auto& pack:result)if(pack.id==id)return {};
        result.push_back({id,folder,source=="built"});
    }
    if(!index.eof())return {};
    for(auto& pack:result){
        if(pack.Load())pack.LoadLabels();
        else pack.id=0;
    }
    std::erase_if(result,[](const Pack& pack){return !pack.id;});
    return result;
}
inline const auto& Packs(){
    static const auto packs=Read();
    return packs;
}
inline std::string Override(uint32_t id,std::string name){
    if(id==4)return trial_spanish::Override(name);
    name=Lower(std::move(name));
    const auto it=std::find(Archives.begin(),Archives.end(),name);
    if(it==Archives.end())return {};
    for(const auto& pack:Packs())if(pack.id==id){
        const auto root=pack.Root();
        std::error_code ec;
        if(!root.empty()&&Plain(root/name,false)&&fs::file_size(root/name,ec)==pack.sizes[it-Archives.begin()]&&!ec)
            return (root/name).string();
    }
    return {};
}
}
