#pragma once
#include <cstdint>

namespace uc_wall_depth {
template<class Key> int32_t ReceiverBias(uint32_t vs, uint32_t ps, const Key& k) {
    // Subdivided receivers lose coplanarity after float projection. The two
    // Forshaw ladder captures exceed the old 64-unit allowance (up to 80 D24
    // units), including the point-light receiver omitted by the original fix.
    const bool receiver=(vs == 0xB01013A1u && ps == 0xB0101860u)||
                        (vs == 0xB0101521u && ps == 0xB0101920u);
    if (receiver && k.zen && !k.zwrite &&
        k.zfunc == 0x203 && k.blend && k.src == 1 && k.dst == 1 && k.zbias == -3)
        return -96;
    return k.zbias;
}
}
