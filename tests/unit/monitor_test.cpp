#include "fake/fake.hpp"

#include <vcpilot/vcpilot.hpp>

#include <catch2/catch_test_macros.hpp>

#include <thread>

using namespace vcpilot;
using Writes = std::vector<fake::Write>;

namespace {

using namespace std::chrono_literals;

constexpr Options fast{.retries = 3, .command_gap = 0ms};

Monitor only(std::shared_ptr<fake::FakeMonitor> monitor, Options options = fast) {
    fake::connect({std::move(monitor)});
    auto monitors = list_monitors(options);
    REQUIRE(monitors);
    REQUIRE(monitors->size() == 1);
    return std::move(monitors->front());
}

template <class T>
Errc code_of(const Result<T>& result) {
    REQUIRE_FALSE(result);
    return result.error().code;
}

}  // namespace

TEST_CASE("listing describes every monitor") {
    fake::connect({fake::external_monitor(), fake::laptop_panel()});
    const auto monitors = list_monitors();
    REQUIRE(monitors);
    REQUIRE(monitors->size() == 2);

    const auto& external = (*monitors)[0].info();
    CHECK(external.id == "DEL-40F1-SN1");
    CHECK(external.manufacturer == "DEL");
    CHECK(external.model == "DELL U2720Q");
    CHECK(external.serial == "SN1");
    CHECK(external.kind == MonitorKind::external);

    const auto& panel = (*monitors)[1].info();
    CHECK(panel.id == "LEN-40A9");
    CHECK(panel.model == "40A9");
    CHECK(panel.kind == MonitorKind::built_in);
}

TEST_CASE("listing talks to no monitor") {
    const auto monitor = fake::external_monitor();
    only(monitor);
    CHECK(monitor->calls == 0);
}

TEST_CASE("listing reports failures and bad options") {
    fake::fail_enumeration();
    CHECK(code_of(list_monitors()) == Errc::system_failure);
    CHECK(code_of(list_monitors({.retries = -1})) == Errc::invalid_argument);
}

TEST_CASE("no monitors is not an error") {
    fake::connect({});
    const auto monitors = list_monitors();
    REQUIRE(monitors);
    CHECK(monitors->empty());
}

TEST_CASE("values convert between percent and the monitor's own range") {
    const auto fake = fake::external_monitor();
    auto monitor = only(fake);

    CHECK(monitor.brightness() == 75);
    CHECK(monitor.contrast() == 60);
    CHECK(monitor.volume() == 20);  // 10 of 50

    REQUIRE(monitor.set_volume(50));
    CHECK(fake->writes == Writes{{0x62, 25}});
    CHECK(monitor.volume() == 50);
}

TEST_CASE("percent survives a round trip on a 255-step monitor") {
    const auto fake = fake::external_monitor();
    fake->codes[0x10] = {0, 255};
    auto monitor = only(fake);
    for (int percent = 0; percent <= 100; ++percent) {
        REQUIRE(monitor.set_brightness(percent));
        CHECK(monitor.brightness() == percent);
    }
}

TEST_CASE("odd monitor values stay in range") {
    const auto fake = fake::external_monitor();
    fake->codes[0x10] = {120, 100};
    fake->codes[0x12] = {0, 0};
    auto monitor = only(fake);
    CHECK(monitor.brightness() == 100);
    CHECK(code_of(monitor.contrast()) == Errc::not_supported);
    CHECK(code_of(monitor.set_contrast(10)) == Errc::not_supported);
}

TEST_CASE("out of range percent is rejected before reaching the monitor") {
    const auto fake = fake::external_monitor();
    auto monitor = only(fake);
    CHECK(code_of(monitor.set_brightness(-1)) == Errc::invalid_argument);
    CHECK(code_of(monitor.set_brightness(101)) == Errc::invalid_argument);
    CHECK(fake->calls == 0);
}

TEST_CASE("missing settings are reported and never written") {
    const auto fake = fake::external_monitor();
    fake->codes.erase(0x62);
    fake->codes.erase(0x60);
    auto monitor = only(fake);
    CHECK(monitor.supports(Feature::volume) == false);
    CHECK(monitor.supports(Feature::brightness) == true);
    CHECK(code_of(monitor.volume()) == Errc::not_supported);
    CHECK(code_of(monitor.set_volume(10)) == Errc::not_supported);
    CHECK(code_of(monitor.set_input(input_source::hdmi_1)) == Errc::not_supported);
    CHECK(fake->writes.empty());
}

TEST_CASE("support is asked once") {
    const auto fake = fake::external_monitor();
    const auto monitor = only(fake);
    REQUIRE(monitor.supports(Feature::contrast) == true);
    const int calls = fake->calls;
    REQUIRE(monitor.supports(Feature::contrast) == true);
    CHECK(fake->calls == calls);
}

TEST_CASE("a laptop panel offers brightness only") {
    const auto fake = fake::laptop_panel();
    auto monitor = only(fake);
    CHECK(monitor.supports(Feature::brightness) == true);
    for (const auto feature : {Feature::contrast, Feature::volume, Feature::input, Feature::power,
                               Feature::raw_vcp}) {
        CHECK(monitor.supports(feature) == false);
    }
    CHECK(monitor.brightness() == 50);
    REQUIRE(monitor.set_brightness(30));
    CHECK(monitor.brightness() == 30);

    CHECK(code_of(monitor.contrast()) == Errc::not_supported);
    CHECK(code_of(monitor.set_volume(5)) == Errc::not_supported);
    CHECK(code_of(monitor.input()) == Errc::not_supported);
    CHECK(code_of(monitor.set_input(1)) == Errc::not_supported);
    CHECK(code_of(monitor.standby()) == Errc::not_supported);
    CHECK(code_of(monitor.power_off()) == Errc::not_supported);
    CHECK(code_of(monitor.power_on()) == Errc::not_supported);
    CHECK(code_of(monitor.read_raw_vcp(0x10)) == Errc::not_supported);
    CHECK(code_of(monitor.write_raw_vcp(0x10, 1)) == Errc::not_supported);
    CHECK(fake->writes == Writes{{0x10, 30}});
}

TEST_CASE("power commands send the right state") {
    const auto fake = fake::external_monitor();
    auto monitor = only(fake);
    REQUIRE(monitor.standby());
    REQUIRE(monitor.power_off());
    REQUIRE(monitor.power_on());
    CHECK(fake->writes == Writes{{0xD6, 4}, {0xD6, 5}, {0xD6, 1}});
}

TEST_CASE("a power state the monitor does not list is refused") {
    const auto fake = fake::external_monitor();
    fake->capabilities = "(vcp(10 D6(01 04)))";
    auto monitor = only(fake);
    CHECK(monitor.standby());
    CHECK(code_of(monitor.power_off()) == Errc::not_supported);
    CHECK(fake->writes == Writes{{0xD6, 4}});
}

TEST_CASE("power works when the monitor gives no capabilities") {
    const auto fake = fake::external_monitor();
    fake->capabilities.clear();
    auto monitor = only(fake);
    CHECK(monitor.power_off());
    CHECK(fake->writes == Writes{{0xD6, 5}});
}

TEST_CASE("power works when the state is listed but unreadable") {
    const auto fake = fake::external_monitor();
    fake->codes.erase(0xD6);
    auto monitor = only(fake);
    CHECK(monitor.supports(Feature::power) == true);
    CHECK(monitor.standby());
}

TEST_CASE("power is refused when the monitor has none") {
    const auto fake = fake::external_monitor();
    fake->capabilities = "(vcp(10 12))";
    fake->codes.erase(0xD6);
    auto monitor = only(fake);
    CHECK(monitor.supports(Feature::power) == false);
    CHECK(code_of(monitor.standby()) == Errc::not_supported);
    CHECK(fake->writes.empty());
}

TEST_CASE("input reads and switches") {
    const auto fake = fake::external_monitor();
    fake->codes[0x60] = {0x1B0F, 0x12};  // junk in the high byte
    auto monitor = only(fake);
    CHECK(monitor.input() == input_source::display_port_1);
    REQUIRE(monitor.set_input(input_source::hdmi_1));
    CHECK(monitor.input() == input_source::hdmi_1);
}

TEST_CASE("raw access passes values through") {
    const auto fake = fake::external_monitor();
    auto monitor = only(fake);
    const auto value = monitor.read_raw_vcp(0x62);
    REQUIRE(value);
    CHECK(value->current == 10);
    CHECK(value->maximum == 50);
    REQUIRE(monitor.write_raw_vcp(0xE0, 0x1234));
    CHECK(fake->writes == Writes{{0xE0, 0x1234}});
}

TEST_CASE("reads and adjustments are retried") {
    const auto fake = fake::external_monitor();
    auto monitor = only(fake);
    fake->fail_next = 3;
    CHECK(monitor.brightness() == 75);
    fake->fail_next = 3;
    CHECK(monitor.set_brightness(10));
    fake->fail_next = 4;
    CHECK(code_of(monitor.brightness()) == Errc::communication_failed);
}

TEST_CASE("the default retries outlast a monitor that fails fourteen times in a row") {
    const auto fake = fake::external_monitor();
    const auto monitor = only(fake, {.command_gap = 0ms});
    fake->fail_next = 14;
    CHECK(monitor.brightness() == 75);
}

TEST_CASE("retries can be turned off") {
    const auto fake = fake::external_monitor();
    const auto monitor = only(fake, {.retries = 0});
    fake->fail_next = 1;
    CHECK(code_of(monitor.brightness()) == Errc::communication_failed);
    CHECK(fake->calls == 1);
}

TEST_CASE("power, input and raw writes are sent once") {
    const auto fake = fake::external_monitor();
    auto monitor = only(fake);
    REQUIRE(monitor.supports(Feature::power) == true);
    REQUIRE(monitor.supports(Feature::input) == true);

    const auto fails_once = [&](auto command) {
        fake->fail_next = 1;
        const int before = fake->calls;
        CHECK(code_of(command()) == Errc::communication_failed);
        CHECK(fake->calls == before + 1);
    };
    fails_once([&] { return monitor.standby(); });
    fails_once([&] { return monitor.power_off(); });
    fails_once([&] { return monitor.power_on(); });
    fails_once([&] { return monitor.set_input(0x11); });
    fails_once([&] { return monitor.write_raw_vcp(0x10, 1); });
}

TEST_CASE("an unplugged monitor is reported without retrying") {
    const auto fake = fake::external_monitor();
    auto monitor = only(fake);
    fake->unplugged = true;
    CHECK(code_of(monitor.brightness()) == Errc::monitor_gone);
    CHECK(fake->calls == 1);
    CHECK(code_of(monitor.set_brightness(10)) == Errc::monitor_gone);
}

TEST_CASE("commands to one monitor keep their distance, even from two listings") {
    const auto fake = fake::external_monitor();
    const Options spaced{.retries = 0, .command_gap = 20ms};
    auto first = only(fake, spaced);
    auto second = only(fake, spaced);
    const auto start = std::chrono::steady_clock::now();
    REQUIRE(first.brightness());
    REQUIRE(second.brightness());
    REQUIRE(first.power_on());
    CHECK(std::chrono::steady_clock::now() - start >= 40ms);
}

TEST_CASE("commands to one monitor never overlap, even from two listings") {
    const auto fake = fake::external_monitor();
    auto first = only(fake);
    auto second = only(fake);
    {
        std::vector<std::jthread> threads;
        for (int t = 0; t < 4; ++t) {
            threads.emplace_back([&, t] {
                auto& monitor = t % 2 ? first : second;
                for (int i = 0; i < 500; ++i) {
                    (void)monitor.set_brightness(i % 101);
                    (void)monitor.brightness();
                }
            });
        }
    }
    CHECK_FALSE(fake->overlapped);
}
