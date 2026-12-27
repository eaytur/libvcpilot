#include "core/capabilities.hpp"
#include "core/edid.hpp"
#include "core/monitor_id.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>

using namespace vcpilot::detail;
using Values = std::vector<std::uint8_t>;

TEST_CASE("capabilities list codes and their values") {
    const auto caps = parse_capabilities(
        "(prot(monitor)cmds(01 02)vcp(02 10 60( 11 12 0F) d6(01 04 05) DF)mccs_ver(2.1))");
    REQUIRE(caps);
    CHECK(caps->size() == 5);
    CHECK(caps->at(0x10).empty());
    CHECK(caps->at(0x60) == Values{0x11, 0x12, 0x0F});
    CHECK(caps->at(0xD6) == Values{1, 4, 5});
    CHECK(caps->contains(0xDF));
}

TEST_CASE("capabilities may omit spaces and use upper case") {
    const auto caps = parse_capabilities("(VCP(1012D6(0104)))");
    REQUIRE(caps);
    CHECK(caps->size() == 3);
    CHECK(caps->at(0xD6) == Values{1, 4});
}

TEST_CASE("broken capabilities are rejected") {
    CHECK_FALSE(parse_capabilities(""));
    CHECK_FALSE(parse_capabilities("(prot(monitor))"));
    CHECK_FALSE(parse_capabilities("(vcp(10 12"));
    CHECK_FALSE(parse_capabilities("(vcp(10 1"));
    CHECK_FALSE(parse_capabilities("(vcp(10 zz))"));
    CHECK_FALSE(parse_capabilities("(vcp((10)))"));
}

namespace {

std::array<std::uint8_t, 128> sample_edid() {
    std::array<std::uint8_t, 128> edid{0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00,
                                       0x10, 0xAC, 0xF1, 0x40, 0x01, 0x02, 0x00, 0x00};
    const auto put = [&](std::size_t at, std::uint8_t tag, std::string_view text) {
        edid[at + 3] = tag;
        std::ranges::copy(text, edid.begin() + static_cast<std::ptrdiff_t>(at) + 5);
    };
    edid[54] = 0x4D;  // a timing descriptor, not text
    put(72, 0xFF, "ABC123\n      ");
    put(90, 0xFC, "DELL U2720Q\n ");
    return edid;
}

}  // namespace

TEST_CASE("EDID gives the monitor's identity") {
    const auto identity = parse_edid(sample_edid());
    REQUIRE(identity);
    CHECK(identity->manufacturer == "DEL");
    CHECK(identity->product == "40F1");
    CHECK(identity->name == "DELL U2720Q");
    CHECK(identity->serial == "ABC123");
}

TEST_CASE("EDID falls back to the numeric serial") {
    auto edid = sample_edid();
    edid[75] = 0x10;  // no longer a serial descriptor
    CHECK(parse_edid(edid)->serial == "513");
    std::fill_n(edid.begin() + 12, 4, std::uint8_t{0});
    CHECK(parse_edid(edid)->serial.empty());
    std::fill_n(edid.begin() + 12, 4, std::uint8_t{0xFF});
    CHECK(parse_edid(edid)->serial.empty());
}

TEST_CASE("invalid EDID is rejected") {
    auto edid = sample_edid();
    CHECK_FALSE(parse_edid(std::span(edid).first(127)));
    edid[1] = 0;
    CHECK_FALSE(parse_edid(edid));
    edid = sample_edid();
    edid[8] = edid[9] = 0;
    CHECK_FALSE(parse_edid(edid));
}

TEST_CASE("IDs use the port only when they would clash") {
    const Identity a{"DEL", "40F1", "", "SN1", "p1"};
    const Identity b{"DEL", "40F1", "", "SN2", "p2"};
    const Identity c{"DEL", "40F1", "", "", "p3"};
    const Identity d{"DEL", "40F1", "", "", "p4"};
    CHECK(make_ids({a, b, c}) ==
          std::vector<std::string>{"DEL-40F1-SN1", "DEL-40F1-SN2", "DEL-40F1"});
    CHECK(make_ids({c, d}) == std::vector<std::string>{"DEL-40F1@p3", "DEL-40F1@p4"});
    CHECK(make_ids({Identity{"", "", "", "", "p5"}}) == std::vector<std::string>{"UNKNOWN"});
}
