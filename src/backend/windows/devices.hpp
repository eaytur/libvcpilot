#pragma once

#include "core/device.hpp"

#include "windows_api.hpp"

#include <memory>
#include <string>

namespace vcpilot::detail::windows {

/// Takes ownership of a handle from GetPhysicalMonitorsFromHMONITOR.
std::unique_ptr<Device> make_external_monitor(HANDLE physical_monitor, Identity identity);

/// `instance` is the PnP instance path, for example "DISPLAY\LEN40A9\4&abc&0&UID8388688".
std::unique_ptr<Device> make_laptop_panel(std::wstring instance, Identity identity);

}  // namespace vcpilot::detail::windows
