#include "devices.hpp"
#include "win_error.hpp"

#include <lowlevelmonitorconfigurationapi.h>
#include <physicalmonitorenumerationapi.h>

#include <type_traits>
#include <utility>

namespace vcpilot::detail::windows {
namespace {

class ExternalMonitor final : public Device {
public:
    ExternalMonitor(PhysicalMonitor handle, std::wstring instance, Identity identity)
        : handle_(std::move(handle)),
          instance_(std::move(instance)),
          identity_(std::move(identity)) {}

    const Identity& identity() const noexcept override { return identity_; }
    MonitorKind kind() const noexcept override { return MonitorKind::external; }

    Result<std::string> capabilities() override {
        return with_live_handle([](HANDLE handle) -> Result<std::string> {
            DWORD length = 0;  // includes the terminating zero
            if (!GetCapabilitiesStringLength(handle, &length)) {
                return system_error(GetLastError(), "reading the capabilities length");
            }
            std::string text(length, '\0');
            if (!CapabilitiesRequestAndCapabilitiesReply(handle, text.data(), length)) {
                return system_error(GetLastError(), "reading the capabilities");
            }
            if (const auto end = text.find('\0'); end != std::string::npos) text.resize(end);
            return text;
        });
    }

    Result<VcpValue> read(std::uint8_t code) override {
        return with_live_handle([code](HANDLE handle) -> Result<VcpValue> {
            DWORD current = 0;
            DWORD maximum = 0;
            if (!GetVCPFeatureAndVCPFeatureReply(handle, code, nullptr, &current, &maximum)) {
                return system_error(GetLastError(), "reading a monitor setting");
            }
            return VcpValue{static_cast<std::uint16_t>(current),
                            static_cast<std::uint16_t>(maximum)};
        });
    }

    Result<void> write(std::uint8_t code, std::uint16_t value) override {
        return with_live_handle([code, value](HANDLE handle) -> Result<void> {
            if (!SetVCPFeature(handle, code, value)) {
                return system_error(GetLastError(), "changing a monitor setting");
            }
            return {};
        });
    }

private:
    /// Windows destroys every handle when the display layout changes, even if
    /// this monitor is still there. So open it again and repeat the call. That
    /// is safe for writes too: a dead handle never reached the monitor.
    template <class Call>
    std::invoke_result_t<Call, HANDLE> with_live_handle(Call call) {
        auto result = call(handle_.get());
        if (!result && result.error().code == Errc::monitor_gone) {
            if (auto fresh = open_physical_monitor(instance_)) {
                handle_ = std::move(*fresh);
                result = call(handle_.get());
            }
        }
        return result;
    }

    PhysicalMonitor handle_;
    std::wstring instance_;
    Identity identity_;
};

}  // namespace

PhysicalMonitor::~PhysicalMonitor() {
    if (handle_) DestroyPhysicalMonitor(*handle_);
}

std::unique_ptr<Device> make_external_monitor(PhysicalMonitor handle, std::wstring instance,
                                              Identity identity) {
    return std::make_unique<ExternalMonitor>(std::move(handle), std::move(instance),
                                             std::move(identity));
}

}  // namespace vcpilot::detail::windows
