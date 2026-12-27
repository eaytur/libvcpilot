#pragma once

#include <vcpilot/vcpilot.hpp>

#include <string>
#include <string_view>

namespace vcpilot::detail::windows {

/// Turns a Win32 error, or an HRESULT stored in one, into an Error.
std::unexpected<Error> system_error(unsigned long code, std::string_view action);

std::string to_utf8(std::wstring_view text);

}  // namespace vcpilot::detail::windows
