#include "fake.hpp"

#include <thread>
#include <utility>

namespace vcpilot::fake {
namespace {

std::vector<std::shared_ptr<FakeMonitor>>& connected() {
    static std::vector<std::shared_ptr<FakeMonitor>> monitors{external_monitor(), laptop_panel()};
    return monitors;
}

bool enumeration_fails = false;

class FakeDevice final : public detail::Device {
public:
    explicit FakeDevice(std::shared_ptr<FakeMonitor> monitor) : monitor_(std::move(monitor)) {}

    const detail::Identity& identity() const noexcept override { return monitor_->identity; }
    MonitorKind kind() const noexcept override { return monitor_->kind; }

    Result<std::string> capabilities() override {
        const Call call(*monitor_);
        if (auto error = call.error()) return std::unexpected(*error);
        if (monitor_->capabilities.empty()) return failure(Errc::communication_failed);
        return monitor_->capabilities;
    }

    Result<VcpValue> read(std::uint8_t code) override {
        const Call call(*monitor_);
        if (auto error = call.error()) return std::unexpected(*error);
        const auto found = monitor_->codes.find(code);
        if (found == monitor_->codes.end()) return failure(Errc::not_supported);
        return found->second;
    }

    Result<void> write(std::uint8_t code, std::uint16_t value) override {
        const Call call(*monitor_);
        if (auto error = call.error()) return std::unexpected(*error);
        monitor_->writes.push_back({code, value});
        if (const auto found = monitor_->codes.find(code); found != monitor_->codes.end()) {
            found->second.current = value;
        }
        return {};
    }

private:
    static std::unexpected<Error> failure(Errc code) {
        return std::unexpected(Error{code, {}, "simulated"});
    }

    class Call {
    public:
        explicit Call(FakeMonitor& monitor) : monitor_(monitor) {
            if (monitor_.busy.exchange(true)) monitor_.overlapped = true;
            std::this_thread::yield();
            ++monitor_.calls;
            if (monitor_.unplugged) {
                error_ = Error{Errc::monitor_gone, {}, "simulated"};
            } else if (monitor_.fail_next > 0) {
                --monitor_.fail_next;
                error_ = Error{Errc::communication_failed, {}, "simulated"};
            }
        }
        ~Call() { monitor_.busy = false; }
        Call(const Call&) = delete;
        Call& operator=(const Call&) = delete;
        const std::optional<Error>& error() const { return error_; }

    private:
        FakeMonitor& monitor_;
        std::optional<Error> error_;
    };

    std::shared_ptr<FakeMonitor> monitor_;
};

}  // namespace

std::shared_ptr<FakeMonitor> external_monitor(std::string serial) {
    auto monitor = std::make_shared<FakeMonitor>();
    monitor->identity = {"DEL", "40F1", "DELL U2720Q", std::move(serial), "port-1"};
    monitor->capabilities =
        "(prot(monitor)type(lcd)model(U2720Q)cmds(01 02 03)"
        "vcp(10 12 60(0F 11 12) 62 D6(01 04 05))mccs_ver(2.1))";
    monitor->codes[0x10] = {75, 100};
    monitor->codes[0x12] = {60, 100};
    monitor->codes[0x60] = {0x0F, 0x12};
    monitor->codes[0x62] = {10, 50};
    monitor->codes[0xD6] = {1, 5};
    return monitor;
}

std::shared_ptr<FakeMonitor> laptop_panel() {
    auto monitor = std::make_shared<FakeMonitor>();
    monitor->identity = {"LEN", "40A9", "", "", "panel"};
    monitor->kind = MonitorKind::built_in;
    monitor->codes[0x10] = {50, 100};
    return monitor;
}

void connect(std::vector<std::shared_ptr<FakeMonitor>> monitors) {
    connected() = std::move(monitors);
}

void fail_enumeration() { enumeration_fails = true; }

}  // namespace vcpilot::fake

namespace vcpilot::detail {

Result<std::vector<std::unique_ptr<Device>>> enumerate_devices() {
    if (std::exchange(fake::enumeration_fails, false)) {
        return std::unexpected(Error{Errc::system_failure, {}, "simulated"});
    }
    std::vector<std::unique_ptr<Device>> devices;
    for (const auto& monitor : fake::connected()) {
        devices.push_back(std::make_unique<fake::FakeDevice>(monitor));
    }
    return devices;
}

}  // namespace vcpilot::detail
