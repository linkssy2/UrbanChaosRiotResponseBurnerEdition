#include "xbe_online_guide.h"
#include "xbe_online_console.h"
#include "xbe_online_account_disk.h"
#include "xbe_online_guide_input.h"
#include "xbe_online_restart.h"
#include <winhttp.h>
#include <shellapi.h>
#include <condition_variable>
#include <thread>

namespace trial_online {
inline void StageGameAccount(const GameAccount& account){
    const char* selected=std::getenv("UCRR_XBL_SETUP_DIR");
    if(!selected||!*selected||!RuntimeConsole())throw std::runtime_error("Launch through Burner Edition Setup to prepare Xbox Live.");
    const auto directory=std::filesystem::u8path(selected);
    if(!directory.is_absolute()||!std::filesystem::is_directory(directory)||
       (GetFileAttributesW(directory.c_str())&FILE_ATTRIBUTE_REPARSE_POINT))throw std::runtime_error("Invalid online setup directory.");
    const auto disk=AccountDisk(*RuntimeConsole(),account,AccountTimestamp());
    std::string hex;hex.reserve(disk.size()*2);constexpr char digits[]="0123456789abcdef";
    for(auto b:disk){hex+=digits[b>>4];hex+=digits[b&15];}
    Json request={{"serial",std::string(RuntimeConsole()->serial.begin(),RuntimeConsole()->serial.end())},
        {"gamertag",account.gamertag},{"guest_ip",account.guest_ip},{"disk",hex}};
    const auto target=directory/L"pending.json";
    const auto temporary=directory/(L"pending-"+std::to_wstring(GetCurrentProcessId())+L".tmp");
    HANDLE file=CreateFileW(temporary.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot stage game account.");
    const auto text=request.dump();DWORD written=0;
    const bool good=WriteFile(file,text.data(),DWORD(text.size()),&written,nullptr)&&written==text.size()&&FlushFileBuffers(file);
    CloseHandle(file);
    if(!good||!MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
        DeleteFileW(temporary.c_str());throw std::runtime_error("Cannot save game account. Please retry.");
    }
}
struct Internet {
    HINTERNET handle=nullptr;
    explicit Internet(HINTERNET h):handle(h){if(!h)throw Failure(0,"Cannot connect to XB Online.");}
    ~Internet(){WinHttpCloseHandle(handle);}
    Internet(const Internet&)=delete;
    operator HINTERNET()const{return handle;}
};
inline Json Http(const char* method,const std::string& path,const Json& body,const std::string& token){
    const bool native=path=="/api/v1/provision"||path=="/api/v1/xrevive/coop/host"||path=="/api/v1/xrevive/coop/join"||path=="/api/v1/xrevive/coop/invites";
    const bool achievements=path.rfind("/api/profile/",0)==0&&path.size()>26&&path.ends_with("/achievements")&&std::strcmp(method,"GET")==0;
    if((!native&&!achievements&&path.rfind("/api/xbl/",0)!=0)||path.find_first_of("\r\n")!=std::string::npos||path.find('\0')!=std::string::npos||(!token.empty()&&!HeaderToken(token))||(native&&(std::strcmp(method,"POST")||token.empty())))throw Failure(0,"Invalid online request.");
    Internet session(WinHttpOpen(L"BurnerEdition/0.3",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    WinHttpSetTimeouts(session,3000,3000,5000,5000);
    Internet connection(WinHttpConnect(session,native?L"online.xb.live":L"xb.live",INTERNET_DEFAULT_HTTPS_PORT,0));
    const std::wstring verb(method,method+std::strlen(method)),route(path.begin(),path.end());
    Internet request(WinHttpOpenRequest(connection,verb.c_str(),route.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE));
    DWORD policy=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if(!WinHttpSetOption(request,WINHTTP_OPTION_REDIRECT_POLICY,&policy,sizeof policy))throw Failure(0,"Cannot secure online request.");
    std::wstring headers=L"Content-Type: application/json\r\nAccept: application/json\r\n";
    if(!token.empty())headers+=L"X-Session-Key: "+std::wstring(token.begin(),token.end())+L"\r\n";
    const std::string payload=verb==L"POST"?body.dump():std::string{};
    if(!WinHttpSendRequest(request,headers.c_str(),DWORD(headers.size()),payload.empty()?nullptr:const_cast<char*>(payload.data()),DWORD(payload.size()),DWORD(payload.size()),0)||!WinHttpReceiveResponse(request,nullptr))throw Failure(0,"Connection failed. Retry when online. A sent message may already have arrived.");
    DWORD status=0,size=sizeof status;
    if(!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX))throw Failure(0,"Cannot read server status.");
    if(status<200||status>=300){
        throw Failure(status,status==429?"XB Online is busy. Wait before retrying.":status==403?"XB Online declined this action. Check your account or friendship on xb.live.":"XB Online request failed. Please retry.");
    }
    std::string text;char buffer[4096];DWORD read=0;
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    do{
        if(std::chrono::steady_clock::now()>deadline||!WinHttpReadData(request,buffer,sizeof buffer,&read))throw Failure(0,"Server response timed out.");
        if(text.size()+read>256*1024)throw Failure(0,"Server response is too large.");
        text.append(buffer,read);
    }while(read);
    if(text.empty())return Json::object();
    auto result=Json::parse(text,nullptr,false);
    if(!result.is_object())throw Failure(0,"Invalid server response.");
    return result;
}
class Client {
    std::mutex mutex_;std::condition_variable wake_;
    View view_;Command command_;bool queued_=false;uint64_t generation_=0;
    std::jthread worker_;
public:
    explicit Client(Account::Request request=Http,Json console=Json::object()):worker_([this,request=std::move(request),console=std::move(console)](std::stop_token stop){
        Account account([&](const char* method,const std::string& path,const Json& body,const std::string& token){
            if(stop.stop_requested())throw Failure(0,"Online connection stopped.");
            return request(method,path,body,token);
        },console);
        const auto resume=std::getenv("UCRR_XBL_RESUME");
        if(resume&&std::strcmp(resume,"1")==0){
            try{
                const auto saved=TakeRestartSession();
                if(!saved.empty()){
                    account.RestoreSession(saved,std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count());
                    const auto installed=std::getenv("UCRR_XBL_ACCOUNT_NAME");
                    account.view.game_ready=installed&&AccountEqual(installed,account.view.username);
                }
            }catch(const std::exception&){account.view.error="Sign-in could not resume. Please sign in again.";}
            std::lock_guard lock(mutex_);view_=account.view;
        }
        while(!stop.stop_requested()){
            Command command;uint64_t generation;
            {
                std::unique_lock lock(mutex_);
                wake_.wait_for(lock,std::chrono::milliseconds(250),[&]{return queued_||stop.stop_requested();});
                if(stop.stop_requested())break;
                generation=generation_;
                if(queued_){command=std::move(command_);queued_=false;}
                else if(!account.Pending())continue;
            }
            const double now=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
            const bool was_signed_in=!account.view.username.empty();
            account.Execute(command,now);
            if((!was_signed_in&&!account.view.username.empty())||command.action==Action::PrepareGameAccount){
                const auto setup=std::getenv("UCRR_XBL_SETUP_DIR");
                const auto installed=std::getenv("UCRR_XBL_ACCOUNT_NAME");
                if(setup&&*setup){
                    if(installed&&AccountEqual(installed,account.view.username))account.view.game_ready=true;
                    else{
                        if(command.action!=Action::PrepareGameAccount)account.Execute({Action::PrepareGameAccount},now);
                        if(account.GuestAccount()&&account.view.error.empty()){
                            try{SaveRestartSession(account.RestartSession());StageGameAccount(*account.GuestAccount());account.view.game_ready=true;account.view.restart_game=true;}
                            catch(const std::exception&){account.view.error="Could not save Xbox Live setup. Retry game setup.";}
                        }
                    }
                }
            }
            std::lock_guard lock(mutex_);
            if(generation==generation_){view_=account.view;view_.busy=false;}
        }
    }){}
    ~Client(){worker_.request_stop();wake_.notify_all();}
    View Snapshot(){std::lock_guard lock(mutex_);return view_;}
    bool Submit(Command command){
        std::lock_guard lock(mutex_);
        if(command.action==Action::SignOut){++generation_;view_={};}
        else if(view_.busy||queued_)return false;
        view_.busy=true;queued_=true;command_=std::move(command);wake_.notify_all();return true;
    }
};
inline Client& GuideClient(){
    static Client client(Http,RuntimeConsole()?RuntimeConsole()->ProvisionFields():Json::object());
    return client;
}
}
#include "xbe_rex_guide_ui.inc"
