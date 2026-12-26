"""Keep the title's guest network stack and console ABI on the native Linux host."""
from pathlib import Path
import re
import sys

scripts = Path(__file__).resolve().parents[2] / "scripts"
sys.path.insert(0, str(scripts))
import prepare_xbe_online_guest_net as guest
import prepare_xbe_xnet as xnet


def once(text, old, new):
    if text.count(old) != 1:
        raise ValueError("Guest network source contract changed: " + old)
    return text.replace(old, new)


def section(text, start, end):
    pos = text.index(start)
    return text[pos:text.index(end, pos)]


def kernel_exports(linux, title):
    # Preserve the SDK's thread, audio, clock and shutdown paths. Import only the
    # same console and online exports used by the paired Windows runtime.
    linux = '''#include "xbe_online_guest_net.h"
#include "xbe_online_console.h"
#include "xbe_online_des.h"
#include "xbe_online_modexp.h"
#include "xbe_language.h"
''' + linux
    init = "void InitKernelData() {"
    linux = once(linux, init, section(title, "static bool ConsoleRange(", init) +
                 init + "\n    InitOnlineConsole();")
    settings = "KERNEL_EXPORT(24, ExQueryNonVolatileSetting, 5)"
    linux = once(linux, section(linux, settings, "    if (index == 0xFF) {"),
                 section(title, settings, "    if (type_out) W32(type_out, 4);"))
    phy = "KERNEL_EXPORT(252, PhyGetLinkState, 1) { return "
    linux = once(linux, phy + "0; }", phy + "trial_guest_net::LinkState(); }")
    end = "KERNEL_EXPORT(344, XcVerifyPKCS1Signature"
    return once(linux, section(linux, "KERNEL_EXPORT(346, XcDESKeyParity", end),
                section(title, "static void* DesBuffer(", end))


def sockets(text):
    text = re.sub(r" +WSADATA data.*\n", "", text)
    text = re.sub(r"\bint ((?:addr_size|source_size|peer_size|size|from_size)=sizeof )", r"socklen_t \1", text)
    text = re.sub(r"\bSOCKET\b", "int", text)
    return (text.replace("SOCKET_ERROR", "-1").replace("INVALID_SOCKET", "-1")
            .replace("closesocket(", "::close(")
            .replace("WSAGetLastError()", "errno").replace("WSAEWOULDBLOCK", "EWOULDBLOCK")
            .replace("GetTickCount64()", "trial_guest_net::Milliseconds()"))


def bridge(title):
    text = '#include "guest_net/transport.h"\n' + title[title.index('#include "xbe_online_guest_net.h"'):]
    text = once(text, '"xbe_online_nat_crypto.h"', '"guest_net/xbe_online_nat_crypto.h"')
    text = once(text, section(text, "struct Internet {", "    if(reply.size()<12"),
                "Bytes Dns(const Bytes& query){\n    auto reply=PostDns(query);\n")
    text = once(text, "                u_long nonblocking=1;\n", "")
    text = once(text, "||ioctlsocket(socket,FIONBIO,&nonblocking)", "")
    return sockets(text.replace("::socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP)",
                                "::socket(AF_INET,SOCK_DGRAM|SOCK_NONBLOCK|SOCK_CLOEXEC,IPPROTO_UDP)"))


def fixture_console(text):
    text = "#include <sys/stat.h>\n#include <filesystem>\n#include <fstream>\n" + text
    text = once(text, "int main(){", 'int main(){\n    umask(0077);unsetenv("UCRR_XBL_RELAY_SERVER");')
    text = once(text, section(text, "    const auto path=std::filesystem::temp_directory_path()", "    assert(!std::filesystem::exists(path))"),
                '''    char folder[]="/tmp/uc-net-XXXXXX";
    assert(mkdtemp(folder));
    const auto path=std::filesystem::path(folder)/"console.txt";
''')
    return once(text, "assert(std::filesystem::remove(path));",
                "assert(std::filesystem::remove(path));assert(std::filesystem::remove(folder));")


def loopback_fixture(text):
    text = fixture_console(sockets(text))
    text = once(text, "DWORD timeout=2000;", "timeval timeout{2,0};")
    text = once(text, "Sleep(10)", "std::this_thread::sleep_for(std::chrono::milliseconds(10))")
    return (text.replace("_putenv_s(", "setenv(").replace("path.string().c_str())==0", "path.string().c_str(),1)==0")
            .replace('"192.168.77.2")==0', '"192.168.77.2",1)==0'))


def main(sdk, title, stage, tests):
    def emit(name, code):
        output = stage / name
        if not output.exists() or output.read_text() != code:
            output.write_text(code)

    compat = title / "src/compat"
    source = xnet.patch((sdk / "xdk/xnet.cpp").read_text())
    # The POSIX shim aliases select to ws_select. Never expand that macro when
    # resolving the title's SYM_select / GUEST_ORIG(select) registration.
    shim = '#include "xdk/winsock_compat.h"'
    source = once(source, shim, shim + "\n#undef select").replace("::select(", "::ws_select(")
    # Winsock's unreachable-host value is 10065, not 10000 + Linux errno.
    source = once(source, "WSASetLastError(WSAEHOSTUNREACH); return SOCKET_ERROR;", "errno=EHOSTUNREACH; return -1;")
    source = once(source, "Fail(WSAEHOSTUNREACH)", "Fail(10065)")
    source = source.replace("WSAGetLastError()", "(errno == EHOSTUNREACH ? 10065 : WSAGetLastError())")
    marker = '#include "xbe_xnet_address.h"'
    emit("uc_xnet.cpp", once(source, marker, marker + '\n#include "xbe_online_guest_net.h"\n' + guest.WRAPPER))
    emit("uc_xboxkrnl.cpp", kernel_exports((sdk / "kernel/xboxkrnl.cpp").read_text(),
                                           (compat / "xboxkrnl.cpp").read_text()))
    emit("xbe_online_guest_net.cpp", bridge((title / "src/common/xbe_online_guest_net.cpp").read_text()))
    if tests:
        emit("test_xnet_registration.cpp", xnet.fixture(source))
        emit("test_online_guest_net.cpp", loopback_fixture((compat / "test_online_guest_net.cpp").read_text()))
        emit("test_online_console.cpp", fixture_console((compat / "test_online_console.cpp").read_text()))
        test = (scripts / "test_xbe_online_nat.cpp").read_text()
        emit("test_online_nat.cpp", once(test, section(test, "#ifdef _WIN32", '#include "test_xbe_online_nat_vectors.h"'),
                                         '#include "guest_net/xbe_online_nat_crypto.h"\n'))


if __name__ == "__main__":
    main(*map(Path, sys.argv[1:4]), tests="--tests" in sys.argv)
