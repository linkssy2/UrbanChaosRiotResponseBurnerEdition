#pragma once
#include "core/log.h"
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>

namespace uc_progress {
// One renderer. Sample its last blocking call without touching D3D from the guest
// thread, changing GPU timeouts or holding the render queue lock during logging.
inline std::atomic<uint64_t> blocking{0};
inline void Mark(uint64_t value) {
    if (logx::SessionEnabled()) blocking.store(value, std::memory_order_relaxed);
}
inline void Report(unsigned kind, uint64_t target, uint64_t done) {
    const auto value = blocking.load(std::memory_order_relaxed);
    const bool presenting = value == UINT64_MAX;
    LOGR("Render wait: kind=%u target=%llu done=%llu stage=%s fence=%llu",
         kind, target, done, presenting ? "present" : value ? "fence" : "render",
         presenting ? uint64_t(0) : value);
}
inline bool MapFile(const std::string& name) {
    if (name.size() < 7 || _strnicmp(name.c_str(), "D:\\", 3)) return false;
    const char* file = name.c_str() + 3;
    if (!_strnicmp(file, "LoadingScreen", 13) || !_stricmp(file, "coopcharacters.lst")) return true;
    const char* ext = name.c_str() + name.size() - 4;
    return *file >= '0' && *file <= '9' && (!_stricmp(ext, ".geo") || !_stricmp(ext, ".ent"));
}
}
