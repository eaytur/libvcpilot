#pragma once

#include <vcpilot/vcpilot.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// The backend interface: the only thing a platform has to implement.
namespace vcpilot::detail {

/// Raw identity as reported by the monitor and the operating system.
struct Identity {
    std::string manufacturer;  ///< Three-letter code, for example "DEL".
    std::string product;       ///< Product code in hex, for example "40F1".
    std::string name;          ///< Readable model name, may be empty.
    std::string serial;        ///< May be empty.
    std::string port;          ///< Names the connection, stable between runs.
};

/// One physical monitor, addressed with MCCS VCP codes. A built-in panel
/// answers to the brightness code only. Implementations do not retry or lock;
/// the core does both.
class Device {
public:
    Device() = default;
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    virtual ~Device() = default;

    virtual const Identity& identity() const noexcept = 0;
    virtual MonitorKind kind() const noexcept = 0;

    /// The MCCS capabilities string.
    virtual Result<std::string> capabilities() = 0;
    virtual Result<VcpValue> read(std::uint8_t code) = 0;
    virtual Result<void> write(std::uint8_t code, std::uint16_t value) = 0;
};

/// Defined once per backend.
Result<std::vector<std::unique_ptr<Device>>> enumerate_devices();

}  // namespace vcpilot::detail
