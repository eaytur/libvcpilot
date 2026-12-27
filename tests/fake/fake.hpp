#pragma once

#include "core/device.hpp"

#include <atomic>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Simulated monitors, linked in place of a real backend.
namespace vcpilot::fake {

struct FakeMonitor {
    detail::Identity identity;
    MonitorKind kind = MonitorKind::external;
    std::string capabilities;  ///< Empty: the monitor does not answer the request.
    std::map<std::uint8_t, VcpValue> codes;

    int fail_next = 0;       ///< This many calls fail with communication_failed.
    bool unplugged = false;  ///< Every call fails with monitor_gone.

    int calls = 0;
    std::vector<std::pair<std::uint8_t, std::uint16_t>> writes;
    std::atomic<bool> busy = false;
    std::atomic<bool> overlapped = false;  ///< Two commands ran at the same time.
};

std::shared_ptr<FakeMonitor> external_monitor(std::string serial = "SN1");
std::shared_ptr<FakeMonitor> laptop_panel();

/// Replaces the monitors that list_monitors() finds. Until the first call
/// there is one external monitor and one laptop panel.
void connect(std::vector<std::shared_ptr<FakeMonitor>> monitors);

/// Makes the next list_monitors() call fail.
void fail_enumeration();

}  // namespace vcpilot::fake
