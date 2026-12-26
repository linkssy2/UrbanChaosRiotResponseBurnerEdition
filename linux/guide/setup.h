#pragma once
#include "xbe_online_account_disk.h"

namespace trial_online {
inline nlohmann::json GuideConsole() {
    try {
        if (const auto& console=RuntimeConsole()) return console->ProvisionFields();
    } catch(const std::exception&) {}
    return nlohmann::json::object();
}

// Only the guest disk required by the title is handed to the launcher.
// The browser account session stays in this process, even over a restart.
inline void StageGameAccount(const GameAccount& account) {
    const auto* setup=std::getenv("UCRR_XBL_SETUP_DIR");
    const auto* selected=std::getenv("UCRR_XBL_CONSOLE_FILE");
    const auto& console=RuntimeConsole();
    if (!setup || !selected || !console || std::filesystem::path(setup)/"console.txt"!=selected)
        throw std::runtime_error("Invalid online setup directory");
    const auto directory=ProfileDirectory(setup);
    if (ReadIdentity(directory.fd).ProvisionFields()!=console->ProvisionFields())
        throw std::runtime_error("Console changed during setup");
    auto disk=AccountDisk(*console,account,AccountTimestamp());
    constexpr char digits[]="0123456789abcdef";
    std::string hex;
    hex.reserve(2*disk.size());
    for (auto byte : disk) {hex+=digits[byte>>4];hex+=digits[byte&15];}
    OPENSSL_cleanse(disk.data(),disk.size());
    nlohmann::json request={{"serial",std::string(console->serial.begin(),console->serial.end())},
        {"gamertag",account.gamertag},{"guest_ip",account.guest_ip},{"disk",std::move(hex)}};
    auto bytes=request.dump();
    const auto temporary="pending-"+std::to_string(getpid())+".tmp";
    const int fd=directory.fd;
    try {
        WriteNewFile(temporary,bytes.data(),bytes.size(),fd);
        if(renameat(fd,temporary.c_str(),fd,"pending.json")!=0 || fsync(fd)!=0)
            throw std::runtime_error("Could not save account");
    } catch (...) {
        unlinkat(fd,temporary.c_str(),0);
        OPENSSL_cleanse(bytes.data(),bytes.size());
        throw;
    }
    OPENSSL_cleanse(bytes.data(),bytes.size());
}
}
