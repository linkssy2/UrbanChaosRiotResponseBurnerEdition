#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace trial_xnet {
// Urban Chaos registers an empty peer before advertising its own System Link
// session. Xbox XNet accepts this as an opaque address identity. It is not an IP
// destination. Keep it distinct from INADDR_ANY and every loopback test peer.
inline constexpr uint32_t kUnresolvedAddress = 0x010000F0u;
inline uint32_t Address(const uint8_t* xnaddr) {
    uint32_t ip;
    std::memcpy(&ip, xnaddr, sizeof(ip));
    if (ip) return ip == kUnresolvedAddress ? 0 : ip;
    // shortcut: only the title's all-zero placeholder is supported without an IP;
    // real MAC-only remote peers require the Xbox packet transport and resolution.
    return std::all_of(xnaddr, xnaddr + 36, [](uint8_t b) { return b == 0; })
        ? kUnresolvedAddress : 0;
}
inline bool Routable(uint32_t ip) { return ip != kUnresolvedAddress; }
}
