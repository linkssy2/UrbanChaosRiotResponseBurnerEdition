// Private local provisioning helper. Inputs remain untouched; output must not exist.
#include "xbe_online_account_disk.h"
#include <sddl.h>
#include <cstdio>
static std::string Read(const std::filesystem::path& path){
    std::ifstream file(path,std::ios::binary);if(!file)throw std::runtime_error("Profile unavailable");
    std::array<char,16385> bytes{};file.read(bytes.data(),bytes.size());
    if(file.bad()||file.gcount()>16384)throw std::runtime_error("Profile unreadable or oversized");
    return std::string(bytes.data(),size_t(file.gcount()));
}
int main(int argc,char** argv){
    try{
        if(argc!=5)throw std::invalid_argument("Expected console, account, network and new output paths");
        using namespace trial_online;
        const auto console=ParseConsole(Read(std::filesystem::u8path(argv[1])));
        const auto fields=ParseProfileFields(Read(std::filesystem::u8path(argv[2])));
        const auto network=nlohmann::json::parse(Read(std::filesystem::u8path(argv[3])));
        nlohmann::json response={{"success",true},{"gamertag",fields.at("gamertag")},{"email",fields.at("email")},
            {"xuid",fields.at("xuid")},{"user_xuid",fields.at("xuid")},{"user_client_master_key",fields.at("user_key")},
            {"machine_account_key",fields.at("machine_key")},{"guest_ip",network.at("guest_ip")}};
        const auto account=ParseGameAccount(response,fields.at("gamertag").get<std::string>(),fields.at("email").get<std::string>());
        auto image=AccountDisk(console,account,AccountTimestamp());
        const auto path=std::filesystem::u8path(argv[4]);
        if(!path.is_absolute())throw std::invalid_argument("Output path must be absolute");
        struct Descriptor {PSECURITY_DESCRIPTOR p=nullptr;~Descriptor(){if(p)LocalFree(p);}} descriptor;
        if(!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;FA;;;SY)(A;;FA;;;OW)",SDDL_REVISION_1,&descriptor.p,nullptr))throw std::runtime_error("Cannot protect account image");
        SECURITY_ATTRIBUTES attributes{sizeof attributes,descriptor.p,FALSE};
        struct File {HANDLE h=INVALID_HANDLE_VALUE;~File(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}} file;
        file.h=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,&attributes,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file.h==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot create new protected account image");
        DWORD written=0;
        if(!WriteFile(file.h,image.data(),DWORD(image.size()),&written,nullptr)||written!=image.size()||!FlushFileBuffers(file.h))throw std::runtime_error("Account image write failed");
        LARGE_INTEGER zero{};if(!SetFilePointerEx(file.h,zero,nullptr,FILE_BEGIN))throw std::runtime_error("Account image verification failed");
        std::vector<uint8_t> check(image.size());DWORD read=0;
        if(!ReadFile(file.h,check.data(),DWORD(check.size()),&read,nullptr)||read!=check.size()||check!=image)throw std::runtime_error("Account image verification failed");
        SecureZeroMemory(image.data(),image.size());SecureZeroMemory(check.data(),check.size());
        std::puts("Created and verified a new protected account disk; original profiles unchanged.");return 0;
    }catch(...){std::fputs("Account disk preparation failed; credentials withheld. Existing files were not replaced.\n",stderr);return 1;}
}
