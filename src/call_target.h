#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace custom_fields {

enum class CallSiteState {
    Original,   // The bytes match the expected original call.
    Redirected, // Another module redirected the call to code outside the game image.
    Rejected,   // Unknown bytes, or a different target inside the game image.
};

struct CallSiteResult {
    CallSiteState state = CallSiteState::Rejected;
    std::uintptr_t target = 0; // Current call target (original target when state is Original).
};

// Decodes the target of an `E8 rel32` call at `site`.
inline std::uintptr_t DecodeCallTarget(const unsigned char* site, std::uintptr_t siteAddress)
{
    std::int32_t relative = 0;
    std::memcpy(&relative, site + 1, sizeof(relative));
    return static_cast<std::uintptr_t>(static_cast<std::intptr_t>(siteAddress) + 5 + relative);
}

// `site` holds the current bytes, `siteAddress` is the address they live at.
// A call that another module redirected is accepted only when allowChain is set
// and the new target lies outside [imageBase, imageBase + imageSize).
inline CallSiteResult ClassifyCallSite(const unsigned char* site, std::uintptr_t siteAddress,
                                       const unsigned char (&expected)[5], std::uintptr_t imageBase,
                                       std::size_t imageSize, bool allowChain)
{
    CallSiteResult result;
    if (std::memcmp(site, expected, sizeof(expected)) == 0) {
        result.state = CallSiteState::Original;
        result.target = DecodeCallTarget(expected, siteAddress);
        return result;
    }
    if (!allowChain || site[0] != 0xE8) {
        return result;
    }
    const auto target = DecodeCallTarget(site, siteAddress);
    if (target >= imageBase && target - imageBase < imageSize) {
        return result;
    }
    result.state = CallSiteState::Redirected;
    result.target = target;
    return result;
}

} // namespace custom_fields
