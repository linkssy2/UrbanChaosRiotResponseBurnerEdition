// Actual guest Ethernet initializer/callbacks and host bridge; synthetic memory and local UDP only.
#undef NDEBUG
#include "xbe_online_guest_net.cpp"
#include <cassert>
#include <cstdarg>
#include <cstdio>
alignas(64) uint8_t fixture_memory[1<<20]{};
uint8_t* kernel::g_base=fixture_memory;
namespace {
kernel::Thread fixture_thread;
std::vector<X86Func*> fixture_thunks;
std::mutex fixture_dpc_lock;
std::deque<uint32_t> fixture_dpcs;
unsigned completed=0,received=0;
std::vector<uint8_t> received_payload;
constexpr uint32_t network=0x10000,packet=0x14000,frame_address=0x15000;
}
namespace mem {
bool IsCommitted(uint32_t va){return va<sizeof fixture_memory;}
uint32_t AllocSystem(uint32_t size,uint32_t alignment){static uint32_t next=0x20000;next=(next+alignment-1)&~(alignment-1);auto out=next;next+=size;assert(next<sizeof fixture_memory);return out;}
}
void logx::Write(Level,const char*,...){}
namespace dispatch {
uint32_t HostThunk(X86Func* fn){for(size_t i=0;i<fixture_thunks.size();++i)if(fixture_thunks[i]==fn)return 0xfd000000+uint32_t(i)*4;fixture_thunks.push_back(fn);return 0xfd000000+uint32_t(fixture_thunks.size()-1)*4;}
}
namespace kernel {
Thread* Current(){return &fixture_thread;}
void QueueDpc(uint32_t dpc,uint32_t,uint32_t){std::lock_guard lock(fixture_dpc_lock);fixture_dpcs.push_back(dpc);}
// EMITTED_CALL_GUEST
}
void x86_icall(X86Context& ctx,uint8_t* base,uint32_t target){
    if(target==0xfe000000+47*4){kernel::Return(ctx,0,2);return;}
    assert(target>=0xfd000000&&target<0xfd000000+fixture_thunks.size()*4);
    fixture_thunks[(target-0xfd000000)/4](ctx,base);
}
[[noreturn]] void x86_trap(X86Context&,uint32_t,const char*){std::abort();}
void x86_kernel(X86Context& ctx,uint8_t* base,uint32_t ordinal){x86_icall(ctx,base,0xfe000000+ordinal*4);}
X86_FUNC(sub_003D9F92){kernel::Return(ctx,0,1);}
X86_FUNC(sub_003D2112){kernel::W32(ctx.ecx,kernel::R32(ctx.ecx)|kernel::R32(ctx.esp+4));kernel::Return(ctx,0,1);}
X86_FUNC(sub_003D9DBA){kernel::Return(ctx,0,0);}
X86_FUNC(sub_003D9B01){kernel::Return(ctx,kernel::R32(ctx.ecx)-14,0);}
X86_FUNC(sub_003DE6C7){
    using namespace kernel;assert(ctx.ecx==network);auto p=R32(ctx.esp+4);
    assert(R32(ctx.esp+8)==8);const auto* ip=static_cast<const uint8_t*>(HostPtr(R32(p)));
    assert(G<uint16_t>(p+4)>=28&&ip[9]==17);
    const auto length=trial_ethernet::Be16(ip+24);assert(length>=8&&length<=G<uint16_t>(p+4)-20);
    received_payload.assign(ip+28,ip+20+length);++received;Return(ctx,0,2);
}
// UNREACHED_GUEST_FUNCTIONS
// EMITTED_GUEST_FUNCTIONS
X86_FUNC(Complete){assert(ctx.ecx==network&&kernel::R32(ctx.esp+4)==packet);++completed;kernel::Return(ctx,0,1);}
void Invoke(X86Context& ctx,X86Func* fn,uint32_t self,std::initializer_list<uint32_t> args){
    ctx.ecx=self;const auto before=ctx.esp;
    kernel::CallGuest(ctx,dispatch::HostThunk(fn),args);assert(ctx.esp==before&&ctx.ecx==self);
}
int main(){
    using namespace kernel;using namespace trial_ethernet;
    const auto path=std::filesystem::temp_directory_path()/("ucrr-net-test-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64())+".txt");
    assert(!std::filesystem::exists(path));
    {std::ofstream f(path,std::ios::binary);f<<"serial=123456789012\nmac=02:11:22:33:44:55\nhdd_key=0102030405060708090a0b0c0d0e0f10\nonline_key=102030405060708090a0b0c0d0e0f001\n";assert(f.good());}
    assert(_putenv_s("UCRR_XBL_CONSOLE_FILE",path.string().c_str())==0);
    assert(_putenv_s("UCRR_XBL_GUEST_IP","192.168.77.2")==0);
    fixture_thread.kpcr=0x1000;W32(0x1020,0x1028);
    X86Context ctx{};ctx.esp=0xf0000;ctx.fs_base=fixture_thread.kpcr;fixture_thread.ctx=&ctx;
    trial_guest_net::BindCurrentThread();assert(R32(0x1028+0x24c));
    // Original shutdown import address is above the fixture memory. The emitted
    // initializer's import load is replaced with its synthetic kernel thunk.
    G<uint8_t>(network+7)=8;G<uint8_t>(network+0x10)=16;
    W32(network+0x264,0x16000);W32(0x16000,dispatch::HostThunk(__imp__sub_003E1633));W32(0x16004,dispatch::HostThunk(__imp__sub_003E1644));
    Invoke(ctx,__imp__sub_003E16F9,network,{0});
    assert(!std::memcmp(HostPtr(network+0x1e6),trial_online::RuntimeConsole()->mac.data(),6));
    assert((R32(network)&0x80000c00)==0x80000c00);
    Invoke(ctx,__imp__sub_003E0FE1,network,{});
    WSADATA data{};assert(WSAStartup(MAKEWORD(2,2),&data)==0);
    SOCKET echo=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);assert(echo!=INVALID_SOCKET);
    sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_addr.s_addr=htonl(0x7f000001);assert(bind(echo,reinterpret_cast<sockaddr*>(&addr),sizeof addr)==0);
    int addr_size=sizeof addr;assert(getsockname(echo,reinterpret_cast<sockaddr*>(&addr),&addr_size)==0);
    DWORD timeout=2000;assert(setsockopt(echo,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<char*>(&timeout),sizeof timeout)==0);
    // Reserve then release a local port for the guest-owned UDP socket.
    SOCKET reserve=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);sockaddr_in source{};source.sin_family=AF_INET;
    assert(bind(reserve,reinterpret_cast<sockaddr*>(&source),sizeof source)==0);int source_size=sizeof source;assert(getsockname(reserve,reinterpret_cast<sockaddr*>(&source),&source_size)==0);closesocket(reserve);
    Bytes frame(47,0);std::copy(trial_online::RuntimeConsole()->mac.begin(),trial_online::RuntimeConsole()->mac.end(),frame.begin()+6);
    Put16(frame.data()+12,0x800);auto* ip=frame.data()+14;ip[0]=0x45;ip[8]=64;ip[9]=17;Put16(ip+2,33);Put32(ip+12,0xc0a84d02);Put32(ip+16,0x7f000001);Put16(ip+10,uint16_t(~Sum(ip,20)));
    Put16(ip+20,ntohs(source.sin_port));Put16(ip+22,ntohs(addr.sin_port));Put16(ip+24,13);std::copy_n("hello",5,frame.begin()+42);
    std::memcpy(HostPtr(frame_address),frame.data(),frame.size());W32(packet,frame_address+14);G<uint16_t>(packet+4)=33;W32(packet+0x10,dispatch::HostThunk(Complete));
    Invoke(ctx,__imp__sub_003E1273,network,{packet});assert(completed==1);
    char message[32]{};sockaddr_in peer{};int peer_size=sizeof peer;
    assert(recvfrom(echo,message,sizeof message,0,reinterpret_cast<sockaddr*>(&peer),&peer_size)==5&&std::string(message,5)=="hello");
    assert(sendto(echo,"reply",5,0,reinterpret_cast<sockaddr*>(&peer),peer_size)==5);
    for(unsigned i=0;i<200&&!received;++i){
        uint32_t dpc=0;{std::lock_guard lock(fixture_dpc_lock);if(!fixture_dpcs.empty()){dpc=fixture_dpcs.front();fixture_dpcs.pop_front();}}
        if(dpc)CallGuest(ctx,R32(dpc+0xc),{dpc,0,0,0});else Sleep(10);
    }
    assert(received==1&&received_payload==Bytes({'r','e','p','l','y'}));assert(G<uint8_t>(fixture_thread.kpcr+0x24)==0);
    const auto object=R32(network+0x260);Invoke(ctx,trial_guest_net::Detach,object,{});
    assert(!trial_guest_net::S().attached);closesocket(echo);assert(std::filesystem::remove(path));
    std::puts("PASS original guest Ethernet ABI: initialize, attach, send, TX completion, real loopback UDP, receive callback, IRQL restoration and detach");
}
