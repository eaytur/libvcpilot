#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string_view>
#include <vector>

namespace vcpilot::detail {

/// VCP codes a monitor claims to support, with the listed values if any.
using Capabilities = std::map<std::uint8_t, std::vector<std::uint8_t>>;

/// Reads the vcp(...) part of an MCCS capabilities string. Returns nothing
/// when that part is missing or malformed, which real monitors do produce.
std::optional<Capabilities> parse_capabilities(std::string_view text);

}  // namespace vcpilot::detail
