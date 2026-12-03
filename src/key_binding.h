#pragma once

#include <charconv>
#include <string_view>

namespace custom_fields {

struct KeyBinding {
    int key;
    bool ctrl;
    bool alt;
};

inline bool ParseKeyBinding(std::string_view input, KeyBinding& result)
{
    KeyBinding parsed{};
    bool haveKey = false;
    while (!input.empty()) {
        const auto separator = input.find('+');
        auto token = input.substr(0, separator);
        while (!token.empty() && (token.front() == ' ' || token.front() == '\t')) token.remove_prefix(1);
        while (!token.empty() && (token.back() == ' ' || token.back() == '\t')) token.remove_suffix(1);
        if (token.empty() || token.size() > 8) return false;
        char upper[9]{};
        for (std::size_t i = 0; i < token.size(); ++i) {
            const char c = token[i];
            upper[i] = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
        }
        const std::string_view name(upper, token.size());
        if (name == "CTRL") {
            if (parsed.ctrl) return false;
            parsed.ctrl = true;
        } else if (name == "ALT") {
            if (parsed.alt) return false;
            parsed.alt = true;
        } else {
            if (haveKey) return false;
            haveKey = true;
            if (name.size() == 1 && ((name[0] >= 'A' && name[0] <= 'Z') ||
                                     (name[0] >= '0' && name[0] <= '9'))) {
                parsed.key = name[0];
            } else {
                const bool functionKey = name[0] == 'F';
                const auto digits = functionKey ? name.substr(1) : name;
                int number = 0;
                const auto conversion = std::from_chars(digits.data(), digits.data() + digits.size(), number);
                if (digits.empty() || conversion.ec != std::errc{} || conversion.ptr != digits.data() + digits.size()) return false;
                if (functionKey) {
                    if (number < 1 || number > 12) return false;
                    parsed.key = 111 + number;
                } else {
                    if (number < 1 || number > 255) return false;
                    parsed.key = number; // Legacy numeric key codes.
                }
            }
        }
        if (separator == std::string_view::npos) break;
        input.remove_prefix(separator + 1);
        if (input.empty()) return false;
    }
    if (!haveKey) {
        if (!parsed.ctrl && !parsed.alt) return false;
        parsed.key = parsed.ctrl ? 0x11 : 0x12;
    }
    if (parsed.key == 0x11) parsed.ctrl = true;
    if (parsed.key == 0x12) parsed.alt = true;
    result = parsed;
    return true;
}

} // namespace custom_fields
