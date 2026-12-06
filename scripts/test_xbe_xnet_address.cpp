#undef NDEBUG
#include "xbe_xnet_address.h"
#include <array>
#include <cassert>
#include <cstdio>

int main() {
    std::array<uint8_t, 36> address{};
    const auto pending = trial_xnet::Address(address.data());
    assert(pending && !trial_xnet::Routable(pending));
    // Both isolated peers and an ordinary LAN peer retain their exact addresses.
    for (uint32_t ip : {0x0100007Fu, 0x0200007Fu, 0x0501A8C0u}) {
        std::memcpy(address.data(), &ip, 4);
        assert(trial_xnet::Address(address.data()) == ip && trial_xnet::Routable(ip));
    }
    address.fill(0); address[10] = 1;
    assert(trial_xnet::Address(address.data()) == 0);
    address.fill(0); address[35] = 1;
    assert(trial_xnet::Address(address.data()) == 0);
    address.fill(0); std::memcpy(address.data(), &pending, 4);
    assert(trial_xnet::Address(address.data()) == 0);
    assert(trial_xnet::Routable(0xffffffffu));
    std::puts("PASS empty identity, distinct peers, unresolved routing rejection");
}
