#pragma once
#include <filesystem>
#include <stdexcept>
#include <string>

inline std::filesystem::path TrialRecompRuntimeDirectory(const std::filesystem::path& fallback) {
    wchar_t active[2]{};
    if(GetEnvironmentVariableW(L"RECOMPLAUNCHER",active,2)!=1||active[0]!=L'1')return fallback;
    const DWORD size=GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA",nullptr,0);
    if(!size||size>32768)throw std::runtime_error("RecompLauncher data directory is missing");
    std::wstring value(size,L'\0');
    const DWORD copied=GetEnvironmentVariableW(L"RECOMPLAUNCHER_DATA",value.data(),size);
    if(!copied||copied>=size)throw std::runtime_error("RecompLauncher data directory changed");
    value.resize(copied);
    const std::filesystem::path path(value);
    if(!path.is_absolute())throw std::runtime_error("RecompLauncher data directory must be absolute");
    for(const auto& part:path)if(part==L"..")throw std::runtime_error("Invalid RecompLauncher data directory");
    return path/L"GameData"/L"xbe-runtime";
}
