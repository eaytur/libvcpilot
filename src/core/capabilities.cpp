#include "capabilities.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace vcpilot::detail {
namespace {

int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

}  // namespace

std::optional<Capabilities> parse_capabilities(std::string_view text) {
    std::string lower(text);
    std::ranges::transform(lower, lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    constexpr std::string_view marker = "vcp(";
    const auto start = lower.find(marker);
    if (start == std::string::npos) return std::nullopt;

    Capabilities result;
    std::vector<std::uint8_t>* values = nullptr;  // set while inside "D6( ... )"
    std::vector<std::uint8_t>* last = nullptr;

    for (std::size_t i = start + marker.size(); i < lower.size(); ++i) {
        const char c = lower[i];
        if (std::isspace(static_cast<unsigned char>(c))) continue;
        if (c == '(') {
            if (values || !last) return std::nullopt;
            values = last;
            continue;
        }
        if (c == ')') {
            if (!values) return result;
            values = nullptr;
            last = nullptr;
            continue;
        }
        // Codes are two hex digits, with or without spaces between them.
        const int high = hex_digit(c);
        const int low = i + 1 < lower.size() ? hex_digit(lower[i + 1]) : -1;
        if (high < 0 || low < 0) return std::nullopt;
        ++i;
        const auto byte = static_cast<std::uint8_t>(high * 16 + low);
        if (values) {
            values->push_back(byte);
        } else {
            last = &result[byte];
        }
    }
    return std::nullopt;  // never closed: the string was cut off
}

}  // namespace vcpilot::detail
