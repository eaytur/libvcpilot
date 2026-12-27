#include "monitor_id.hpp"

#include <map>

namespace vcpilot::detail {

std::vector<std::string> make_ids(const std::vector<Identity>& identities) {
    std::vector<std::string> ids;
    std::map<std::string, int> uses;
    for (const auto& identity : identities) {
        std::string id = identity.manufacturer.empty() ? "UNKNOWN" : identity.manufacturer;
        if (!identity.product.empty()) id += "-" + identity.product;
        if (!identity.serial.empty()) id += "-" + identity.serial;
        ++uses[id];
        ids.push_back(std::move(id));
    }
    for (std::size_t i = 0; i < ids.size(); ++i) {
        if (uses.at(ids[i]) > 1) ids[i] += "@" + identities[i].port;
    }
    return ids;
}

}  // namespace vcpilot::detail
