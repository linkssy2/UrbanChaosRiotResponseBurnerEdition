#ifdef NDEBUG
#undef NDEBUG
#endif
#define NOMINMAX
#include <windows.h>
#include <cfloat>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <mutex>
#include "imgui.h"
#include "xbe_xrevive_popups_ui.inc"

static std::string Message(uint64_t seq,const std::string& text="Test friend is online"){
    return "{\"popups\":[{\"seq\":"+std::to_string(seq)+",\"at\":0,\"kind\":\"friendOnline\",\"text\":\""+text+"\"}]}";
}
int main(){
    using namespace trial_xrevive;
    std::vector<Popup> rows;
    constexpr uint64_t epoch=1796500000000;
    assert(Parse(Message(epoch),rows)&&rows.size()==1&&rows[0].at==0);
    assert(Parse(Message(epoch,"Quotes: \\\" \\uD83D\\uDD25"),rows));
    assert(rows[0].text=="Quotes: \" \xf0\x9f\x94\xa5");
    assert(Parse("{\"popups\":[{\"text\":\"Hello\",\"kind\":\"message\",\"at\":0,\"seq\":1}]}",rows));
    const std::vector<std::string> bad={"", "{", "{\"popups\":null}","{\"popups\":[],\"other\":1}",
        Message(epoch)+"x",Message(epoch,"\\uD800"),Message(epoch,"\\uDC00"),Message(epoch,"\\u0000"),
        Message(epoch,"\\q"),Message(epoch,std::string(641,'x')),Message(epoch,std::string("\xc0\xaf",2)),
        "{\"popups\":[{\"seq\":1,\"seq\":2,\"at\":0,\"kind\":\"x\",\"text\":\"y\"}]}",
        "{\"popups\":[{\"seq\":18446744073709551616,\"at\":0,\"kind\":\"x\",\"text\":\"y\"}]}",
        "{\"popups\":[{\"seq\":01,\"at\":0,\"kind\":\"x\",\"text\":\"y\"}]}",
        "{\"popups\":[{\"seq\":1,\"at\":0,\"kind\":\"x\"}]}",std::string(MaxFile+1,' ')};
    for(const auto& value:bad){auto before=rows[0].text;assert(!Parse(value,rows)&&rows[0].text==before);}
    auto valid=Message(epoch);for(size_t i=0;i<valid.size();++i)assert(!Parse(valid.substr(0,i),rows));
    std::string many="{\"popups\":[";
    for(int i=0;i<9;++i){if(i)many+=',';many+="{\"seq\":"+std::to_string(epoch+i)+",\"at\":0,\"kind\":\"x\",\"text\":\"y\"}";}
    many+="]}";assert(!Parse(many,rows));
    assert(Parse(Message(epoch),rows));
    Feed feed;feed.Accept(rows,epoch,10);assert(feed.Items(10).size()==1);
    feed.Accept(rows,epoch,11);assert(feed.Items(11).size()==1);
    assert(feed.Items(16).empty());feed.Accept(rows,epoch,17);assert(feed.Items(17).empty());
    rows[0].seq=epoch-20000;feed.Accept(rows,epoch,18);assert(feed.Items(18).empty());
    rows[0].seq=UINT64_MAX;feed.Accept(rows,epoch,18);assert(feed.Items(18).empty());
    rows[0].seq=epoch+1;feed.Accept(rows,epoch,19);assert(feed.Items(19).size()==1);
    for(unsigned i=2;i<8;++i){rows[0].seq=epoch+i;feed.Accept(rows,epoch,19);}
    assert(feed.Items(19).size()==3);

    ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;
    unsigned char* pixels;int w,h;io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);io.Fonts->SetTexID(ImTextureID(1));
    for(const ImVec2 size:{ImVec2(1280,720),ImVec2(2560,1440),ImVec2(640,480)}){
        io.DisplaySize=size;io.DeltaTime=1.f/60;ImGui::NewFrame();
        Draw(feed,19);assert(ImGui::GetForegroundDrawList()->VtxBuffer.Size>0);
        ImGui::Render();assert(!io.WantCaptureMouse&&!io.WantCaptureKeyboard);
    }
    ImGui::DestroyContext();

    wchar_t temp[MAX_PATH];assert(GetTempPathW(MAX_PATH,temp));
    const auto path=std::filesystem::path(temp)/(L"burner-popup-test-"+std::to_wstring(GetCurrentProcessId())+L".json");
    auto write=[&](const std::string& data){std::ofstream f(path,std::ios::binary|std::ios::trunc);f<<data;assert(f.good());};
    write(Message(epoch));assert(Read(path.wstring(),rows)&&rows.size()==1);
    write("{");assert(!Read(path.wstring(),rows));
    write(std::string(MaxFile+1,' '));assert(!Read(path.wstring(),rows));
    write(Message(epoch));assert(SetEnvironmentVariableW(L"XREVIVE_POPUP_FILE",path.c_str()));
    {
        Reader reader;bool received=false;
        for(int i=0;i<30&&!received;++i){auto next=reader.Take();received=!next.empty();std::this_thread::sleep_for(std::chrono::milliseconds(50));}
        assert(received);
    }
    SetEnvironmentVariableW(L"XREVIVE_POPUP_FILE",nullptr);
    assert(std::filesystem::remove(path));
    wchar_t old_local[32768];const DWORD old_size=GetEnvironmentVariableW(L"LOCALAPPDATA",old_local,32768);
    assert(old_size&&old_size<32768);
    const auto root=path.parent_path()/(L"burner-xrevive-discovery-"+std::to_wstring(GetCurrentProcessId()));
    const auto client=root/L"com.teraflopping.xrevive";
    assert(!std::filesystem::exists(root));
    assert(SetEnvironmentVariableW(L"LOCALAPPDATA",root.c_str()));
    assert(PopupPath().empty()); // An uninstalled client creates no worker.
    assert(std::filesystem::create_directories(client));
    const auto automatic=client/L"game-popups.json";
    assert(PopupPath()==automatic.wstring());
    {   // Attach before the client publishes its first notification.
        Reader reader;
        {std::ofstream f(automatic);f<<Message(epoch);assert(f.good());}
        bool received=false;
        for(int i=0;i<30&&!received;++i){received=!reader.Take().empty();std::this_thread::sleep_for(std::chrono::milliseconds(50));}
        assert(received);
    }
    assert(SetEnvironmentVariableW(L"XREVIVE_POPUP_FILE",path.c_str()));assert(PopupPath()==path.wstring());
    for(const wchar_t* invalid:{L"relative.json",L"\\\\server\\share\\popups.json",L"C:\\file:stream"}){
        assert(SetEnvironmentVariableW(L"XREVIVE_POPUP_FILE",invalid));assert(PopupPath().empty());
    }
    assert(SetEnvironmentVariableW(L"XREVIVE_POPUP_FILE",nullptr));
    assert(SetEnvironmentVariableW(L"LOCALAPPDATA",old_local));
    assert(std::filesystem::remove(automatic));assert(std::filesystem::remove(client));assert(std::filesystem::remove(root));
    std::puts("XRevive popup parser, expiry, duplicate, renderer/input and file-reader tests passed");
}
