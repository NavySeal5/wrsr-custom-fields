#include "../src/call_target.h"

#include <cassert>

namespace {

void WriteCall(unsigned char (&bytes)[5], std::uintptr_t site, std::uintptr_t target)
{
    bytes[0] = 0xE8;
    const auto relative = static_cast<std::int32_t>(target - (site + 5));
    std::memcpy(bytes + 1, &relative, sizeof(relative));
}

} // namespace

int main()
{
    using namespace custom_fields;
    constexpr std::uintptr_t base = 0x140000000;
    constexpr std::size_t size = 0x1000000;
    constexpr std::uintptr_t site = base + 0x4A8FC7;
    unsigned char expected[5];
    WriteCall(expected, site, base + 0x3367F0);

    unsigned char current[5];
    std::memcpy(current, expected, 5);
    auto result = ClassifyCallSite(current, site, expected, base, size, false);
    assert(result.state == CallSiteState::Original && result.target == base + 0x3367F0);
    result = ClassifyCallSite(current, site, expected, base, size, true);
    assert(result.state == CallSiteState::Original && result.target == base + 0x3367F0);

    WriteCall(current, site, base + size + 0x2000); // Outside the image, forward.
    assert(ClassifyCallSite(current, site, expected, base, size, false).state == CallSiteState::Rejected);
    result = ClassifyCallSite(current, site, expected, base, size, true);
    assert(result.state == CallSiteState::Redirected && result.target == base + size + 0x2000);

    WriteCall(current, site, base - 0x10000); // Outside the image, below the base.
    result = ClassifyCallSite(current, site, expected, base, size, true);
    assert(result.state == CallSiteState::Redirected && result.target == base - 0x10000);

    WriteCall(current, site, base + 0x1234); // Different target inside the image: wrong build.
    assert(ClassifyCallSite(current, site, expected, base, size, true).state == CallSiteState::Rejected);
    WriteCall(current, site, base); // First byte of the image.
    assert(ClassifyCallSite(current, site, expected, base, size, true).state == CallSiteState::Rejected);
    WriteCall(current, site, base + size - 1); // Last byte of the image.
    assert(ClassifyCallSite(current, site, expected, base, size, true).state == CallSiteState::Rejected);
    WriteCall(current, site, base + size); // First byte past the image.
    assert(ClassifyCallSite(current, site, expected, base, size, true).state == CallSiteState::Redirected);

    WriteCall(current, site, base + size + 0x2000);
    current[0] = 0xE9; // Not a call.
    assert(ClassifyCallSite(current, site, expected, base, size, true).state == CallSiteState::Rejected);
    return 0;
}
