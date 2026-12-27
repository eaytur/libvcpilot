#include <vcpilot/vcpilot.hpp>

#include "capabilities.hpp"
#include "device.hpp"
#include "monitor_id.hpp"
#include "vcp.hpp"

#include <algorithm>
#include <chrono>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

namespace vcpilot {
namespace {

using namespace detail;

std::unexpected<Error> fail(Errc code, std::string message) {
    return std::unexpected(Error{code, {}, std::move(message)});
}

/// The same monitor can be listed twice, giving two Monitor objects. They
/// must still take turns, so this belongs to the ID and not the object.
struct Line {
    std::mutex mutex;
    std::chrono::steady_clock::time_point last_command{};
};

std::shared_ptr<Line> line_to(const std::string& id) {
    static std::mutex guard;
    static std::map<std::string, std::weak_ptr<Line>> lines;
    const std::lock_guard lock(guard);
    auto& slot = lines[id];
    auto line = slot.lock();
    if (!line) {
        line = std::make_shared<Line>();
        slot = line;
    }
    return line;
}

}  // namespace

// Public Monitor functions take the lock; Impl functions expect it to be held.
struct Monitor::Impl {
    std::unique_ptr<Device> device;
    MonitorInfo info;
    Options options;
    std::shared_ptr<Line> line;

    bool capabilities_loaded = false;
    std::optional<Capabilities> capabilities;
    std::map<std::uint8_t, bool> offered;  // answers from the monitor so far
    std::map<std::uint8_t, std::uint16_t> maximums;

    bool built_in() const { return info.kind == MonitorKind::built_in; }

    std::unexpected<Error> not_supported(std::string_view what) const {
        return fail(Errc::not_supported, info.id + " does not support " + std::string(what));
    }

    /// Every command goes through here, to keep the gap between them.
    template <class Call>
    auto send(Call call) {
        if (!built_in()) std::this_thread::sleep_until(line->last_command + options.command_gap);
        auto result = call(*device);
        line->last_command = std::chrono::steady_clock::now();
        return result;
    }

    Result<void> write(std::uint8_t code, std::uint16_t value) {
        return send([&](Device& to) { return to.write(code, value); });
    }

    template <class Call>
    auto with_retries(Call call) {
        auto result = send(call);
        for (int i = 0; i < options.retries && !result &&
                        result.error().code == Errc::communication_failed; ++i) {
            result = send(call);
        }
        return result;
    }

    Result<VcpValue> read(std::uint8_t code) {
        auto value = with_retries([&](Device& from) { return from.read(code); });
        if (value) {
            offered[code] = true;
            maximums[code] = value->maximum;
        } else if (value.error().code == Errc::not_supported) {
            offered[code] = false;
        }
        return value;
    }

    /// Reading a code is quicker and more truthful than the capabilities
    /// string, which many monitors get wrong.
    Result<bool> offers(std::uint8_t code) {
        if (built_in() && code != vcp::brightness) return false;
        if (const auto known = offered.find(code); known != offered.end()) return known->second;
        const auto value = read(code);
        if (value) return true;
        if (value.error().code == Errc::not_supported) return false;
        return std::unexpected(value.error());
    }

    const std::optional<Capabilities>& load_capabilities() {
        if (!capabilities_loaded) {
            const auto text = with_retries([](Device& from) { return from.capabilities(); });
            if (text) capabilities = parse_capabilities(*text);
            capabilities_loaded = true;
        }
        return capabilities;
    }

    Result<bool> offers_power() {
        if (built_in()) return false;
        // Some monitors accept power commands but refuse to report the state.
        if (const auto& caps = load_capabilities(); caps && caps->contains(vcp::power)) return true;
        return offers(vcp::power);
    }

    Result<int> percent(std::uint8_t code, std::string_view name) {
        if (built_in() && code != vcp::brightness) return not_supported(name);
        const auto value = read(code);
        if (!value) return std::unexpected(value.error());
        if (value->maximum == 0) return not_supported(name);
        const int raw = std::min(value->current, value->maximum);
        return (raw * 100 + value->maximum / 2) / value->maximum;
    }

    Result<void> set_percent(std::uint8_t code, int percent, std::string_view name) {
        if (percent < 0 || percent > 100) {
            return fail(Errc::invalid_argument, std::string(name) + " must be from 0 to 100");
        }
        const auto available = offers(code);
        if (!available) return std::unexpected(available.error());
        if (!*available || maximums[code] == 0) return not_supported(name);
        const auto raw = static_cast<std::uint16_t>((percent * maximums[code] + 50) / 100);
        return with_retries([&](Device& to) { return to.write(code, raw); });
    }

    Result<void> set_power(std::uint8_t state, std::string_view name) {
        const auto available = offers_power();
        if (!available) return std::unexpected(available.error());
        if (!*available) return not_supported(name);
        // Monitors ignore a state they do not know, so check the listed ones.
        if (capabilities) {
            const auto listed = capabilities->find(vcp::power);
            if (listed != capabilities->end() && !listed->second.empty() &&
                std::ranges::find(listed->second, state) == listed->second.end()) {
                return not_supported(name);
            }
        }
        return write(vcp::power, state);
    }
};

std::string_view to_string(Errc code) noexcept {
    switch (code) {
        case Errc::not_supported: return "not_supported";
        case Errc::invalid_argument: return "invalid_argument";
        case Errc::monitor_gone: return "monitor_gone";
        case Errc::access_denied: return "access_denied";
        case Errc::communication_failed: return "communication_failed";
        case Errc::system_failure: return "system_failure";
    }
    return "unknown";
}

Monitor::Monitor(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
Monitor::Monitor(Monitor&&) noexcept = default;
Monitor& Monitor::operator=(Monitor&&) noexcept = default;
Monitor::~Monitor() = default;

const MonitorInfo& Monitor::info() const noexcept { return impl_->info; }

Result<bool> Monitor::supports(Feature feature) const {
    const std::lock_guard lock(impl_->line->mutex);
    switch (feature) {
        case Feature::brightness: return impl_->offers(vcp::brightness);
        case Feature::contrast: return impl_->offers(vcp::contrast);
        case Feature::volume: return impl_->offers(vcp::volume);
        case Feature::input: return impl_->offers(vcp::input);
        case Feature::power: return impl_->offers_power();
        case Feature::raw_vcp: return !impl_->built_in();
    }
    return fail(Errc::invalid_argument, "unknown feature");
}

Result<int> Monitor::brightness() const {
    const std::lock_guard lock(impl_->line->mutex);
    return impl_->percent(vcp::brightness, "brightness");
}

Result<void> Monitor::set_brightness(int percent) {
    const std::lock_guard lock(impl_->line->mutex);
    return impl_->set_percent(vcp::brightness, percent, "brightness");
}

Result<int> Monitor::contrast() const {
    const std::lock_guard lock(impl_->line->mutex);
    return impl_->percent(vcp::contrast, "contrast");
}

Result<void> Monitor::set_contrast(int percent) {
    const std::lock_guard lock(impl_->line->mutex);
    return impl_->set_percent(vcp::contrast, percent, "contrast");
}

Result<int> Monitor::volume() const {
    const std::lock_guard lock(impl_->line->mutex);
    return impl_->percent(vcp::volume, "volume");
}

Result<void> Monitor::set_volume(int percent) {
    const std::lock_guard lock(impl_->line->mutex);
    return impl_->set_percent(vcp::volume, percent, "volume");
}

Result<std::uint8_t> Monitor::input() const {
    const std::lock_guard lock(impl_->line->mutex);
    if (impl_->built_in()) return impl_->not_supported("input selection");
    const auto value = impl_->read(vcp::input);
    if (!value) return std::unexpected(value.error());
    return static_cast<std::uint8_t>(value->current & 0xFF);  // some fill the high byte with junk
}

Result<void> Monitor::set_input(std::uint8_t source) {
    const std::lock_guard lock(impl_->line->mutex);
    const auto available = impl_->offers(vcp::input);
    if (!available) return std::unexpected(available.error());
    if (!*available) return impl_->not_supported("input selection");
    return impl_->write(vcp::input, source);
}

Result<void> Monitor::standby() {
    const std::lock_guard lock(impl_->line->mutex);
    return impl_->set_power(vcp::power_standby, "standby");
}

Result<void> Monitor::power_off() {
    const std::lock_guard lock(impl_->line->mutex);
    return impl_->set_power(vcp::power_off, "full power off");
}

Result<void> Monitor::power_on() {
    const std::lock_guard lock(impl_->line->mutex);
    if (impl_->built_in()) return impl_->not_supported("power control");
    // No support check: a sleeping monitor may obey but not answer questions.
    return impl_->write(vcp::power, vcp::power_on);
}

Result<VcpValue> Monitor::read_raw_vcp(std::uint8_t code) const {
    const std::lock_guard lock(impl_->line->mutex);
    if (impl_->built_in()) return impl_->not_supported("raw VCP access");
    return impl_->read(code);
}

Result<void> Monitor::write_raw_vcp(std::uint8_t code, std::uint16_t value) {
    const std::lock_guard lock(impl_->line->mutex);
    if (impl_->built_in()) return impl_->not_supported("raw VCP access");
    return impl_->write(code, value);
}

Result<std::vector<Monitor>> list_monitors(Options options) {
    if (options.retries < 0 || options.command_gap.count() < 0) {
        return fail(Errc::invalid_argument, "options must not be negative");
    }
    auto devices = enumerate_devices();
    if (!devices) return std::unexpected(devices.error());

    std::vector<Identity> identities;
    for (const auto& device : *devices) identities.push_back(device->identity());
    const auto ids = make_ids(identities);

    std::vector<Monitor> monitors;
    for (std::size_t i = 0; i < devices->size(); ++i) {
        const auto& identity = identities[i];
        auto impl = std::make_unique<Monitor::Impl>();
        impl->info = {.id = ids[i],
                      .manufacturer = identity.manufacturer,
                      .model = identity.name.empty() ? identity.product : identity.name,
                      .serial = identity.serial,
                      .kind = (*devices)[i]->kind()};
        impl->device = std::move((*devices)[i]);
        impl->options = options;
        impl->line = line_to(ids[i]);
        monitors.push_back(Monitor(std::move(impl)));
    }
    return monitors;
}

}  // namespace vcpilot
