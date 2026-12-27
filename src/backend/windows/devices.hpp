#pragma once

#include "core/device.hpp"

#include "windows_api.hpp"

#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace vcpilot::detail::windows {

/// Owns a handle from GetPhysicalMonitorsFromHMONITOR. Windows does hand out
/// zero as a valid handle, so it cannot be used to mean "none".
class PhysicalMonitor {
public:
    explicit PhysicalMonitor(HANDLE handle) : handle_(handle) {}
    PhysicalMonitor(PhysicalMonitor&& other) noexcept
        : handle_(std::exchange(other.handle_, std::nullopt)) {}
    PhysicalMonitor& operator=(PhysicalMonitor&& other) noexcept {
        std::swap(handle_, other.handle_);
        return *this;
    }
    ~PhysicalMonitor();

    HANDLE get() const { return *handle_; }

private:
    std::optional<HANDLE> handle_;  // empty once moved from
};

/// Opens the external monitor with this PnP instance path. Empty when Windows
/// does not list it at the moment.
std::optional<PhysicalMonitor> open_physical_monitor(const std::wstring& instance);

std::unique_ptr<Device> make_external_monitor(PhysicalMonitor handle, std::wstring instance,
                                              Identity identity);

/// `instance` is the PnP instance path, for example "DISPLAY\LEN40A9\4&abc&0&UID8388688".
std::unique_ptr<Device> make_laptop_panel(std::wstring instance, Identity identity);

}  // namespace vcpilot::detail::windows
