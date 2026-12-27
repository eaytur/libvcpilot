#include "devices.hpp"
#include "win_error.hpp"

#include "core/edid.hpp"

#include <physicalmonitorenumerationapi.h>

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Two Windows APIs are needed. QueryDisplayConfig knows who each monitor is,
// and GetPhysicalMonitorsFromHMONITOR gives the handles that control it. They
// meet at the display device name, for example "\\.\DISPLAY1".
namespace vcpilot::detail {
namespace windows {
namespace {

struct Target {
    std::wstring display;   ///< "\\.\DISPLAY1"
    std::wstring instance;  ///< "DISPLAY\DEL40F1\5&abc&0&UID4352"
    std::wstring name;
    bool built_in;
};

/// "\\?\DISPLAY#DEL40F1#5&abc&0&UID4352#{guid}" becomes
/// "DISPLAY\DEL40F1\5&abc&0&UID4352".
std::wstring instance_from_path(std::wstring_view path) {
    constexpr std::wstring_view prefix = L"\\\\?\\";
    if (path.starts_with(prefix)) path.remove_prefix(prefix.size());
    if (const auto guid = path.rfind(L"#{"); guid != path.npos) path = path.substr(0, guid);
    std::wstring instance(path);
    std::ranges::replace(instance, L'#', L'\\');
    return instance;
}

bool is_built_in(DISPLAYCONFIG_VIDEO_OUTPUT_TECHNOLOGY technology) {
    switch (technology) {
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_INTERNAL:
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_LVDS:
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_DISPLAYPORT_EMBEDDED:
        case DISPLAYCONFIG_OUTPUT_TECHNOLOGY_UDI_EMBEDDED:
            return true;
        default:
            return false;
    }
}

Result<std::vector<Target>> active_targets() {
    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    LONG result = ERROR_SUCCESS;
    do {  // the layout can change between the two calls
        UINT32 path_count = 0;
        UINT32 mode_count = 0;
        result = GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &path_count, &mode_count);
        if (result != ERROR_SUCCESS) break;
        paths.resize(path_count);
        modes.resize(mode_count);
        result = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &path_count, paths.data(), &mode_count,
                                    modes.data(), nullptr);
        paths.resize(std::min<std::size_t>(path_count, paths.size()));
    } while (result == ERROR_INSUFFICIENT_BUFFER);
    if (result != ERROR_SUCCESS) {
        return system_error(static_cast<unsigned long>(result), "listing the displays");
    }

    std::vector<Target> targets;
    for (const auto& path : paths) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
        source.header = {DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(source),
                         path.sourceInfo.adapterId, path.sourceInfo.id};
        DISPLAYCONFIG_TARGET_DEVICE_NAME target{};
        target.header = {DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME, sizeof(target),
                         path.targetInfo.adapterId, path.targetInfo.id};
        // A display unplugged at this very moment is simply not listed.
        if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS ||
            DisplayConfigGetDeviceInfo(&target.header) != ERROR_SUCCESS) {
            continue;
        }
        targets.push_back({source.viewGdiDeviceName, instance_from_path(target.monitorDevicePath),
                           target.monitorFriendlyDeviceName,
                           is_built_in(target.outputTechnology)});
    }
    return targets;
}

std::vector<std::uint8_t> read_edid(const std::wstring& instance) {
    const std::wstring key =
        L"SYSTEM\\CurrentControlSet\\Enum\\" + instance + L"\\Device Parameters";
    DWORD size = 0;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key.c_str(), L"EDID", RRF_RT_REG_BINARY, nullptr, nullptr,
                     &size) != ERROR_SUCCESS) {
        return {};
    }
    std::vector<std::uint8_t> edid(size);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key.c_str(), L"EDID", RRF_RT_REG_BINARY, nullptr,
                     edid.data(), &size) != ERROR_SUCCESS) {
        return {};
    }
    edid.resize(size);
    return edid;
}

Identity identify(const Target& target) {
    Identity identity = parse_edid(read_edid(target.instance)).value_or(Identity{});
    if (identity.manufacturer.empty()) {
        // "DISPLAY\DEL40F1\..." carries the maker and product as well.
        const std::string instance = to_utf8(target.instance);
        const auto begin = instance.find('\\') + 1;
        const std::string code = instance.substr(begin, instance.find('\\', begin) - begin);
        if (code.size() == 7) {
            identity.manufacturer = code.substr(0, 3);
            identity.product = code.substr(3);
        }
    }
    if (!target.name.empty()) identity.name = to_utf8(target.name);
    // The last part names the connector and stays the same between restarts.
    const auto last = target.instance.rfind(L'\\');
    identity.port = to_utf8(last == std::wstring::npos ? target.instance
                                                       : target.instance.substr(last + 1));
    return identity;
}

using Handles = std::vector<PhysicalMonitor>;

BOOL CALLBACK collect_handles(HMONITOR monitor, HDC, LPRECT, LPARAM parameter) {
    auto& handles = *reinterpret_cast<std::map<std::wstring, Handles>*>(parameter);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    DWORD count = 0;
    if (!GetMonitorInfoW(monitor, &info) ||
        !GetNumberOfPhysicalMonitorsFromHMONITOR(monitor, &count) || count == 0) {
        return TRUE;
    }
    std::vector<PHYSICAL_MONITOR> physical(count);
    if (GetPhysicalMonitorsFromHMONITOR(monitor, count, physical.data())) {
        for (const auto& item : physical) {
            handles[info.szDevice].emplace_back(item.hPhysicalMonitor);
        }
    }
    return TRUE;
}

struct Connected {
    Target target;
    std::optional<PhysicalMonitor> handle;  ///< Empty for a built-in panel.
};

Result<std::vector<Connected>> connected_monitors() {
    auto targets = active_targets();
    if (!targets) return std::unexpected(targets.error());

    std::map<std::wstring, Handles> handles;
    EnumDisplayMonitors(nullptr, nullptr, collect_handles, reinterpret_cast<LPARAM>(&handles));

    std::map<std::wstring, std::vector<Target>> by_display;
    for (auto& target : *targets) by_display[target.display].push_back(std::move(target));

    std::vector<Connected> connected;
    for (auto& [display, shown] : by_display) {
        Handles& found = handles[display];
        // Usually one of each. In duplicate mode one display has several, and
        // Windows does not say which handle is which; both lists follow the
        // same order in practice. If the counts differ, guessing could control
        // the wrong monitor, so external ones are left out.
        const bool matched = found.size() == shown.size();
        for (std::size_t i = 0; i < shown.size(); ++i) {
            if (shown[i].built_in) {
                connected.push_back({std::move(shown[i]), std::nullopt});
            } else if (matched) {
                connected.push_back({std::move(shown[i]), std::move(found[i])});
            }
        }
    }
    return connected;
}

}  // namespace

std::optional<PhysicalMonitor> open_physical_monitor(const std::wstring& instance) {
    auto connected = connected_monitors();
    if (!connected) return std::nullopt;
    for (auto& monitor : *connected) {
        if (monitor.target.instance == instance) return std::move(monitor.handle);
    }
    return std::nullopt;
}

}  // namespace windows

Result<std::vector<std::unique_ptr<Device>>> enumerate_devices() {
    auto connected = windows::connected_monitors();
    if (!connected) return std::unexpected(connected.error());

    std::vector<std::unique_ptr<Device>> devices;
    for (auto& [target, handle] : *connected) {
        auto identity = windows::identify(target);
        devices.push_back(
            target.built_in
                ? windows::make_laptop_panel(std::move(target.instance), std::move(identity))
                : windows::make_external_monitor(std::move(*handle), std::move(target.instance),
                                                 std::move(identity)));
    }
    return devices;
}

}  // namespace vcpilot::detail
