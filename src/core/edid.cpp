#include "edid.hpp"

#include <algorithm>
#include <array>
#include <cstdio>

namespace vcpilot::detail {
namespace {

constexpr std::size_t block_size = 128;
constexpr std::array<std::uint8_t, 8> header{0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};

std::string descriptor_text(std::span<const std::uint8_t> bytes) {
    std::string text;
    for (const auto b : bytes) {
        if (b == 0x0A || b == 0x00) break;
        if (b >= 0x20 && b < 0x7F) text.push_back(static_cast<char>(b));
    }
    const auto first = text.find_first_not_of(' ');
    if (first == std::string::npos) return {};
    return text.substr(first, text.find_last_not_of(' ') - first + 1);
}

}  // namespace

std::optional<Identity> parse_edid(std::span<const std::uint8_t> edid) {
    if (edid.size() < block_size || !std::ranges::equal(edid.first<8>(), header)) {
        return std::nullopt;
    }

    Identity identity;

    const unsigned letters = edid[8] * 256u + edid[9];
    for (const unsigned shift : {10u, 5u, 0u}) {
        const unsigned letter = (letters >> shift) & 0x1F;
        if (letter < 1 || letter > 26) return std::nullopt;
        identity.manufacturer.push_back(static_cast<char>('A' + letter - 1));
    }

    std::array<char, 5> product{};
    std::snprintf(product.data(), product.size(), "%02X%02X", edid[11], edid[10]);
    identity.product = product.data();

    // Four 18-byte descriptors; text ones start with 00 00 00 <tag> 00.
    for (std::size_t at = 54; at + 18 <= 126; at += 18) {
        const auto descriptor = edid.subspan(at, 18);
        if (descriptor[0] != 0 || descriptor[1] != 0 || descriptor[2] != 0) continue;
        if (descriptor[3] == 0xFC) identity.name = descriptor_text(descriptor.subspan(5));
        if (descriptor[3] == 0xFF) identity.serial = descriptor_text(descriptor.subspan(5));
    }

    if (identity.serial.empty()) {
        const std::uint32_t number = edid[12] | edid[13] << 8 | edid[14] << 16 |
                                     static_cast<std::uint32_t>(edid[15]) << 24;
        // All zeros or all ones means "not set".
        if (number != 0 && number != 0xFFFFFFFF) identity.serial = std::to_string(number);
    }
    return identity;
}

}  // namespace vcpilot::detail
