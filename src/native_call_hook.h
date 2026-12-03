#pragma once

#include "tesmio_api.h"

#include <Windows.h>
#include <cstdint>
#include <cstring>
#include <limits>

template <typename Callback>
bool HookNativeCall(const TsmHost& host, std::size_t rva, const unsigned char (&expected)[5],
                    Callback callback)
{
    auto* site = host.exeBase + rva;
    if (!host.allocNear || std::memcmp(site, expected, sizeof(expected)) != 0) {
        return false;
    }
    auto* relay = host.allocNear(site, 14);
    if (!relay) {
        return false;
    }
    const auto displacement = reinterpret_cast<std::intptr_t>(relay) -
        reinterpret_cast<std::intptr_t>(site + sizeof(expected));
    if (displacement < std::numeric_limits<std::int32_t>::min() ||
        displacement > std::numeric_limits<std::int32_t>::max()) {
        return false;
    }
    const unsigned char jump[] = {0xFF, 0x25, 0, 0, 0, 0};
    std::memcpy(relay, jump, sizeof(jump));
    std::memcpy(relay + sizeof(jump), &callback, sizeof(callback));
    if (!FlushInstructionCache(GetCurrentProcess(), relay, 14)) {
        return false;
    }
    DWORD protection = 0;
    if (!VirtualProtect(site, sizeof(expected), PAGE_EXECUTE_READWRITE, &protection)) {
        return false;
    }
    const auto relative = static_cast<std::int32_t>(displacement);
    std::memcpy(site + 1, &relative, sizeof(relative));
    FlushInstructionCache(GetCurrentProcess(), site, sizeof(expected));
    DWORD previousProtection = 0;
    VirtualProtect(site, sizeof(expected), protection, &previousProtection);
    return true;
}
