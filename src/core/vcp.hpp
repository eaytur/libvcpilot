#pragma once

#include <cstdint>

// Codes and values from the VESA Monitor Control Command Set (MCCS).
namespace vcpilot::detail::vcp {

inline constexpr std::uint8_t brightness = 0x10;
inline constexpr std::uint8_t contrast = 0x12;
inline constexpr std::uint8_t input = 0x60;
inline constexpr std::uint8_t volume = 0x62;
inline constexpr std::uint8_t power = 0xD6;

inline constexpr std::uint8_t power_on = 0x01;
inline constexpr std::uint8_t power_standby = 0x04;
inline constexpr std::uint8_t power_off = 0x05;

}  // namespace vcpilot::detail::vcp
