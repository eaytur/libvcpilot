#pragma once

#include "device.hpp"

#include <string>
#include <vector>

namespace vcpilot::detail {

/// One ID per identity, in order: MANUFACTURER-PRODUCT[-SERIAL]. The port is
/// appended only where that would not be unique.
std::vector<std::string> make_ids(const std::vector<Identity>& identities);

}  // namespace vcpilot::detail
