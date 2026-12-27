#include "win_error.hpp"

#include "windows_api.hpp"

namespace vcpilot::detail::windows {
namespace {

// From winerror.h. Spelled out here because MinGW does not have them.
constexpr unsigned long monitor_not_connected = 0xC0262338;
constexpr unsigned long i2c_not_supported = 0xC0262580;
constexpr unsigned long i2c_no_device = 0xC0262581;
constexpr unsigned long vcp_not_supported = 0xC0262584;
constexpr unsigned long invalid_monitor_handle = 0xC026258C;
constexpr unsigned long monitor_no_longer_exists = 0xC026258D;
// The range of I2C and DDC/CI transfer errors that contains the ones above.
constexpr unsigned long first_transfer_error = 0xC0262581;
constexpr unsigned long last_transfer_error = 0xC026258B;
constexpr unsigned long current_above_maximum = 0xC02625D8;

Errc classify(unsigned long code) {
    switch (code) {
        case i2c_not_supported:
        case vcp_not_supported:
        case ERROR_NOT_SUPPORTED:
            return Errc::not_supported;
        case monitor_not_connected:
        case invalid_monitor_handle:
        case monitor_no_longer_exists:
        case ERROR_INVALID_HANDLE:
            return Errc::monitor_gone;
        case ERROR_ACCESS_DENIED:
        case static_cast<unsigned long>(E_ACCESSDENIED):
            return Errc::access_denied;
        case current_above_maximum:
            return Errc::communication_failed;
        default:
            return code >= first_transfer_error && code <= last_transfer_error
                       ? Errc::communication_failed
                       : Errc::system_failure;
    }
}

}  // namespace

std::unexpected<Error> system_error(unsigned long code, std::string_view action) {
    std::string message(action);
    message += " failed";
    if (code == i2c_no_device) message += " (is DDC/CI turned on in the monitor's own menu?)";
    return std::unexpected(Error{classify(code),
                                 std::error_code(static_cast<int>(code), std::system_category()),
                                 std::move(message)});
}

std::string to_utf8(std::wstring_view text) {
    if (text.empty()) return {};
    const int length = static_cast<int>(text.size());
    const int size =
        WideCharToMultiByte(CP_UTF8, 0, text.data(), length, nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), length, result.data(), size, nullptr, nullptr);
    return result;
}

}  // namespace vcpilot::detail::windows
