"""Keep the shared Guide, account state machine and title menu actions on Linux."""


def between(text, start, end, replacement):
    pos = text.index(start)
    return text[:pos] + replacement + text[text.index(end, pos+len(start)):]


def once(text, anchor, replacement):
    if text.count(anchor) != 1:
        raise ValueError(f"Unexpected Guide source near {anchor!r}")
    return text.replace(anchor, replacement)


def profiles(common, emit):
    console = (common/"xbe_online_console.h").read_text()
    console = between(console, "inline std::optional<ConsoleIdentity> LoadConsole(",
                      "// Selected once", '#include "guide/identity.inc"\n')
    emit("xbe_online_console.h", '#include "guide/files.h"\n'+console)

    provider = (common/"xbe_online_des.h").read_text()
    provider = between(provider, "#ifndef NOMINMAX", "namespace trial_des", """#include <memory>
#include <openssl/crypto.h>
#include <openssl/evp.h>
""")
    provider = provider[:provider.index("inline void Check(NTSTATUS")] + '#include "guide/provider.inc"\n}\n'
    emit("xbe_online_des.h", provider.replace("SecureZeroMemory(", "OPENSSL_cleanse("))

    disk = (common/"xbe_online_account_disk.h").read_text()
    disk = between(disk, "    struct Algorithm", "inline void Disk32(", """
    std::array<uint8_t,20> result{};
    unsigned int written=0;
    if(key_size>INT_MAX || !HMAC(EVP_sha1(),key,int(key_size),data,size,result.data(),&written) || written!=result.size())
        throw std::runtime_error("Cannot sign guest account");
    return result;
}
""")
    disk = between(disk, "    FILETIME time;", "    constexpr uint64_t epoch=", """
    using namespace std::chrono;
    const uint64_t ticks=116444736000000000ULL +
        duration_cast<duration<int64_t,std::ratio<1,10000000>>>(system_clock::now().time_since_epoch()).count();
""")
    emit("xbe_online_account_disk.h", '#include <openssl/hmac.h>\n#include <chrono>\n' +
         disk.replace("SecureZeroMemory(", "OPENSSL_cleanse("))


def client(text):
    # Never persist or reload a web session in the native runtime.
    text = text[text.index("class Client {"):text.index("inline Client& GuideClient()")]
    text = between(text, '        const auto resume=', '        while(!stop.stop_requested())', '')
    text = between(text, '            const bool was_signed_in=', '            if(generation==generation_)', """
            account.Execute(command,now);
            std::lock_guard lock(mutex_);
            if (generation!=generation_ || stop.stop_requested()) continue;
            if (!account.view.username.empty()) {
                const auto installed=std::getenv("UCRR_XBL_ACCOUNT_NAME");
                account.view.game_ready=installed&&AccountEqual(installed,account.view.username);
#ifdef UC_NATIVE_XBL_SETUP
                if(command.action==Action::PrepareGameAccount && account.GuestAccount() && account.view.error.empty()){
                    try{StageGameAccount(*account.GuestAccount());account.view.restart_game=true;}
                    catch(const std::exception&){account.view.error="Could not save Xbox Live setup. Retry game setup.";}
                }
#endif
            }
""")
    return """#pragma once
#include "guide/http.h"
#include <condition_variable>
#include <thread>
#include <mutex>
#ifdef UC_NATIVE_XBL_SETUP
#include "guide/setup.h"
#endif
namespace trial_online {
""" + text + """
inline Client& GuideClient(){
#ifdef UC_NATIVE_XBL_SETUP
    static Client client(Http,GuideConsole());
#else
    static Client client;
#endif
    return client;
}
}
"""


def adapt(ui, common, emit):
    profiles(common,emit)
    emit("guide_client.h", client((common/"xbe_online_guide_ui.inc").read_text()))
    emit("xbe_online_guide_ui.inc", '''#include "xbe_online_guide_input.h"
#include "guide_client.h"
#include "xbe_rex_guide_ui.inc"
''')
    pictures = (common/"xbe_online_gamerpic.h").read_text()
    pictures = between(pictures,"        std::ofstream file(", "    nlohmann::json Read()",
                       "        WriteNewFile(path,bytes,size);\n    }\n")
    pictures = once(pictures, '            auto data=Read();', '''            if(std::filesystem::exists(path_)&&
               (std::filesystem::status(path_).permissions()&std::filesystem::perms::owner_write)==std::filesystem::perms::none)
                return false;
            auto data=Read();''')
    emit("xbe_online_gamerpic.h", '#include "guide/files.h"\n' + pictures)

    rex = (common/"xbe_rex_guide_ui.inc").read_text()
    rex = once(rex, '#include "xbe_online_gamerpic_image.h"', '#include "guide/desktop.h"')
    rex = between(rex, "        const auto owner=static_cast<HWND>", "    void BuildRows()", """
        if(!trial_online::ChooseGamerpic(request,static_cast<SDL_Window*>(app::Window()))){
            picture_import_.reset();picture_error_="Could not open the picture chooser. Please retry.";
        }
    }
""")
    rex = rex.replace('ShellExecuteA(nullptr,"open",', 'trial_online::OpenBrowser(')
    rex = rex.replace(',nullptr,nullptr,SW_SHOWNORMAL)', ')')
    rex = once(rex, 'ExitProcess(0x58424C01);', 'std::_Exit(73);')
    rex = once(rex, 'if(TrialOnlineGameStart()){state_=state;return;}',
               'if(TrialOnlineGameStart()){*this=GuideDialog();state_=state;return;}')
    rex = once(rex, 'return value&&std::strcmp(value,"1")==0;',
               'return value&&std::strcmp(value,"1")==0&&std::getenv("UCRR_XBL_ACCOUNT_NAME");')
    rex = once(rex, '        if((page.kind==PageKind::kHome||page.kind==PageKind::kSignInHome)&&TrialOnlineGameAvailable())',
               '''        const auto installed=std::getenv("UCRR_XBL_ACCOUNT_NAME");
        const bool guest_match=installed&&*installed&&(state_.username.empty()||trial_online::AccountEqual(installed,state_.username));
        if((page.kind==PageKind::kHome||page.kind==PageKind::kSignInHome)&&guest_match&&TrialOnlineGameAvailable())''')
    rex = once(rex, 'const unsigned game_actions=TrialOnlineHubActions();',
               'const unsigned game_actions=guest_match?TrialOnlineHubActions():0;')
    rex = between(rex, '            if(!state_.game_ready&&std::getenv(', '            row("Guide picture"', """
#ifdef UC_NATIVE_XBL_SETUP
            if(installed&&*installed&&!guest_match)
                text("Another Xbox Live account is installed. Your Guide sign-in is separate.");
            else if(!state_.game_ready&&std::getenv("UCRR_XBL_SETUP_DIR")&&TrialOnlineAtMainMenu())
                row("Set up Xbox Live","Send console and account details to online.xb.live and restart",[this]{Submit(A::PrepareGameAccount);},true);
#endif
""")
    emit("xbe_rex_guide_ui.inc", rex)
    popups = (common/"xbe_xrevive_popups_ui.inc").read_text()
    popups = between(popups, "inline std::wstring PopupPath()", "class Reader", """
inline std::filesystem::path PopupPath(){
    const auto* file=std::getenv("XREVIVE_POPUP_FILE");
    return file && *file=='/' ? file : "";
}
inline bool Read(const std::filesystem::path& path,std::vector<Popup>& rows){
    std::string text;
    return trial_online::ReadFile(path,MaxFile,text,true)&&Parse(text,rows);
}
""")
    popups = once(popups, "const std::wstring path=PopupPath()", "const auto path=PopupPath()")
    emit("xbe_xrevive_popups_ui.inc", '#include "guide/files.h"\n' + popups)
    # A validated local Xbox account is sufficient for the original menu.
    # Guide browser sign-in remains independent and is only needed for social actions.
    ui = once(ui, "!frontend.online_signed_in&&s.rows[index].enabled",
              '!frontend.online_signed_in&&!std::getenv("UCRR_XBL_ACCOUNT_NAME")&&s.rows[index].enabled')
    return between(ui, "    if(!TrialLoadFrontendFonts(", "    if(body_font)io.FontDefault", """
    if(!TrialLoadFrontendFonts(io.Fonts,game,body_font,title_font))
        body_font=title_font=io.Fonts->AddFontDefault();
""")


def vulkan(text):
    text = once(text, "    struct Frame {", """    struct Frame {
        Atlas guide_picture{};
        uint64_t guide_revision=0, guide_present=UINT64_MAX;""")
    text = once(text, "    uint64_t RollCallMenuTexture(", """    uint64_t GuidePictureTexture(const uint8_t*,size_t,uint64_t);
    uint64_t RollCallMenuTexture(""")
    text = once(text, '#include "roll_call/ui/atlas.inc"', '''#include "roll_call/ui/atlas.inc"
// PrepareUi runs after the current slot's fence. A prior frame may still
// sample its own picture, so retire only this slot's descriptor.
uint64_t VulkanBackend::GuidePictureTexture(const uint8_t* rgba,size_t bytes,uint64_t revision) {
    if(!rgba || bytes!=64*64*4 || !revision || !imguiPool_)return 0;
    auto& f=Cur();
    auto& picture=f.guide_picture;
    if (picture.descriptor && revision!=f.guide_revision) {
        if(f.guide_present==presents_)return 0;
        vkFreeDescriptorSets(device_,imguiPool_,1,&picture.descriptor);
        picture.descriptor=VK_NULL_HANDLE;
        DestroyImage(picture.image);
    }
    f.guide_revision=revision;
    f.guide_present=presents_;
    if(picture.descriptor)return reinterpret_cast<uint64_t>(picture.descriptor);
    return UploadUiImage(picture,rgba,64);
}''')
    text = once(text, "    for (auto& atlas : atlases_) {", """    for (auto& f : frames_) {
        auto& picture=f.guide_picture;
        if(picture.descriptor)vkFreeDescriptorSets(device_,imguiPool_,1,&picture.descriptor);
        DestroyImage(picture.image);
    }
    for (auto& atlas : atlases_) {""")
    return text + """
uint64_t TrialGuidePictureTexture(const uint8_t* rgba,size_t bytes,uint64_t revision) {
    return gpu::ui_owner ? gpu::ui_owner->GuidePictureTexture(rgba,bytes,revision) : 0;
}
"""
