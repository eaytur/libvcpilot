#pragma once

#include <vcpilot/export.hpp>

#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace vcpilot {

enum class Errc {
    not_supported,         ///< The monitor does not offer this setting.
    invalid_argument,      ///< The caller passed a value outside the allowed range.
    monitor_gone,          ///< The monitor was unplugged or replaced. List again.
    access_denied,         ///< The operating system refused access.
    communication_failed,  ///< The monitor did not answer, or answered with garbage.
    system_failure,        ///< Any other operating system error.
};

VCPILOT_API std::string_view to_string(Errc code) noexcept;

struct Error {
    Errc code;
    std::error_code system;  ///< The original OS error, for debugging. May be empty.
    std::string message;
};

template <class T>
using Result = std::expected<T, Error>;

enum class Feature { brightness, contrast, volume, input, power, raw_vcp };
enum class MonitorKind { external, built_in };

struct MonitorInfo {
    std::string id;  ///< Stable between runs. See the README for how it is built.
    std::string manufacturer;
    std::string model;
    std::string serial;  ///< Empty when the monitor does not report one.
    MonitorKind kind;
};

/// Common values for Monitor::set_input. Vendors may define others.
namespace input_source {
inline constexpr std::uint8_t vga_1 = 0x01;
inline constexpr std::uint8_t vga_2 = 0x02;
inline constexpr std::uint8_t dvi_1 = 0x03;
inline constexpr std::uint8_t dvi_2 = 0x04;
inline constexpr std::uint8_t display_port_1 = 0x0F;
inline constexpr std::uint8_t display_port_2 = 0x10;
inline constexpr std::uint8_t hdmi_1 = 0x11;
inline constexpr std::uint8_t hdmi_2 = 0x12;
}  // namespace input_source

struct VcpValue {
    std::uint16_t current;
    std::uint16_t maximum;
};

struct Options {
    /// Extra attempts after a communication failure. Applies to reads and to
    /// brightness, contrast and volume. Everything else is sent once.
    ///
    /// The default is high because some monitors lose track of the exchange and
    /// only recover after a number of further commands, however long you wait.
    /// A Samsung LS27DG30X needs seven, at times twice in a row.
    int retries = 15;
    /// Quiet time between two commands to the same external monitor, retries
    /// included. Some monitors reject a command that comes too soon.
    std::chrono::milliseconds command_gap{50};
};

/// One monitor. All calls block, and may be made from several threads:
/// commands to the same monitor run one at a time. As with any object, do not
/// move or destroy a Monitor while another thread is using it.
class Monitor {
public:
    VCPILOT_API Monitor(Monitor&&) noexcept;
    VCPILOT_API Monitor& operator=(Monitor&&) noexcept;
    VCPILOT_API ~Monitor();

    VCPILOT_API const MonitorInfo& info() const noexcept;

    /// Asks the monitor on first use and remembers the answer.
    VCPILOT_API Result<bool> supports(Feature feature) const;

    /// Percent, 0 to 100.
    VCPILOT_API Result<int> brightness() const;
    VCPILOT_API Result<void> set_brightness(int percent);
    VCPILOT_API Result<int> contrast() const;
    VCPILOT_API Result<void> set_contrast(int percent);
    VCPILOT_API Result<int> volume() const;
    VCPILOT_API Result<void> set_volume(int percent);

    /// See vcpilot::input_source for common values.
    VCPILOT_API Result<std::uint8_t> input() const;
    VCPILOT_API Result<void> set_input(std::uint8_t source);

    /// Screen dark. WARNING: standby() and power_off() can leave a monitor that
    /// ignores software, and sometimes its own button, until its power is cut.
    /// Do not send commands to a monitor while it is dark.
    VCPILOT_API Result<void> standby();
    /// Like pressing the power button. Some monitors cannot be woken by
    /// software afterwards and need the physical button.
    VCPILOT_API Result<void> power_off();
    VCPILOT_API Result<void> power_on();

    VCPILOT_API Result<VcpValue> read_raw_vcp(std::uint8_t code) const;
    /// WARNING: sent as is, without any check. Raw codes reach factory reset
    /// and undocumented vendor settings.
    VCPILOT_API Result<void> write_raw_vcp(std::uint8_t code, std::uint16_t value);

private:
    struct Impl;
    explicit Monitor(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;

    friend VCPILOT_API Result<std::vector<Monitor>> list_monitors(Options options);
};

/// Lists the active monitors. Call again after plugging or unplugging.
VCPILOT_API Result<std::vector<Monitor>> list_monitors(Options options = {});

}  // namespace vcpilot
