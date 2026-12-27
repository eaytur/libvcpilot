#pragma once

#include "device.hpp"

#include <cstdint>
#include <optional>
#include <span>

namespace vcpilot::detail {

/// Reads manufacturer, product, name and serial from an EDID block. The port
/// is left empty, because only the operating system knows it.
std::optional<Identity> parse_edid(std::span<const std::uint8_t> edid);

}  // namespace vcpilot::detail
