#include "devices.hpp"
#include "win_error.hpp"

#include <lowlevelmonitorconfigurationapi.h>
#include <physicalmonitorenumerationapi.h>

#include <utility>

namespace vcpilot::detail::windows {
namespace {

class ExternalMonitor final : public Device {
public:
    ExternalMonitor(HANDLE handle, Identity identity)
        : handle_(handle), identity_(std::move(identity)) {}
    ~ExternalMonitor() override { DestroyPhysicalMonitor(handle_); }

    const Identity& identity() const noexcept override { return identity_; }
    MonitorKind kind() const noexcept override { return MonitorKind::external; }

    Result<std::string> capabilities() override {
        DWORD length = 0;  // includes the terminating zero
        if (!GetCapabilitiesStringLength(handle_, &length)) {
            return system_error(GetLastError(), "reading the capabilities length");
        }
        std::string text(length, '\0');
        if (!CapabilitiesRequestAndCapabilitiesReply(handle_, text.data(), length)) {
            return system_error(GetLastError(), "reading the capabilities");
        }
        text.resize(text.find('\0') == std::string::npos ? text.size() : text.find('\0'));
        return text;
    }

    Result<VcpValue> read(std::uint8_t code) override {
        DWORD current = 0;
        DWORD maximum = 0;
        if (!GetVCPFeatureAndVCPFeatureReply(handle_, code, nullptr, &current, &maximum)) {
            return system_error(GetLastError(), "reading a monitor setting");
        }
        return VcpValue{static_cast<std::uint16_t>(current), static_cast<std::uint16_t>(maximum)};
    }

    Result<void> write(std::uint8_t code, std::uint16_t value) override {
        if (!SetVCPFeature(handle_, code, value)) {
            return system_error(GetLastError(), "changing a monitor setting");
        }
        return {};
    }

private:
    HANDLE handle_;
    Identity identity_;
};

}  // namespace

std::unique_ptr<Device> make_external_monitor(HANDLE physical_monitor, Identity identity) {
    return std::make_unique<ExternalMonitor>(physical_monitor, std::move(identity));
}

}  // namespace vcpilot::detail::windows
