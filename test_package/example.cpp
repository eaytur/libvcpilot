#include <vcpilot/vcpilot.hpp>

#include <iostream>

// Only shows that the package links and runs. Finding no monitor, or having no
// desktop at all, is normal on a build server.
int main() {
    const auto monitors = vcpilot::list_monitors();
    if (!monitors) {
        std::cout << to_string(monitors.error().code) << ": " << monitors.error().message << '\n';
        return 0;
    }
    std::cout << monitors->size() << " monitor(s)\n";
    for (const auto& monitor : *monitors) {
        std::cout << monitor.info().id << "  " << monitor.info().model << '\n';
    }
}
