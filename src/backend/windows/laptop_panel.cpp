#include "devices.hpp"
#include "win_error.hpp"

#include "core/vcp.hpp"

#include <objbase.h>
#include <oleauto.h>
#include <wbemidl.h>

#include <memory>
#include <utility>

// Laptop panels have no DDC/CI. Windows offers their brightness through two WMI
// classes, WmiMonitorBrightness and WmiMonitorBrightnessMethods.
namespace vcpilot::detail::windows {
namespace {

/// Joins this thread to COM for one call. A thread that already uses another
/// COM mode, such as a Qt UI thread, works as it is and is left alone.
class ComScope {
public:
    ComScope() : result_(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {}
    ~ComScope() {
        if (SUCCEEDED(result_)) CoUninitialize();
    }
    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;
    HRESULT error() const { return result_ == RPC_E_CHANGED_MODE ? S_OK : result_; }

private:
    HRESULT result_;
};

struct Release {
    void operator()(IUnknown* object) const { object->Release(); }
};
template <class T>
using ComPtr = std::unique_ptr<T, Release>;

struct FreeString {
    void operator()(OLECHAR* text) const { SysFreeString(text); }
};
using Bstr = std::unique_ptr<OLECHAR, FreeString>;

Bstr bstr(const wchar_t* text) { return Bstr(SysAllocString(text)); }

class Variant {
public:
    Variant() { VariantInit(&value); }
    ~Variant() { VariantClear(&value); }
    Variant(const Variant&) = delete;
    Variant& operator=(const Variant&) = delete;
    VARIANT value;
};

std::unexpected<Error> wmi_error(HRESULT result, std::string_view action) {
    auto error = system_error(static_cast<unsigned long>(result), action);
    if (result == static_cast<HRESULT>(WBEM_E_NOT_SUPPORTED) ||
        result == static_cast<HRESULT>(WBEM_E_INVALID_CLASS)) {
        error.error().code = Errc::not_supported;
    } else if (result == static_cast<HRESULT>(WBEM_E_ACCESS_DENIED)) {
        error.error().code = Errc::access_denied;
    }
    return error;
}

Result<ComPtr<IWbemServices>> connect() {
    IWbemLocator* raw_locator = nullptr;
    HRESULT result = CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_IWbemLocator, reinterpret_cast<void**>(&raw_locator));
    if (FAILED(result)) return wmi_error(result, "starting WMI");
    const ComPtr<IWbemLocator> locator(raw_locator);

    IWbemServices* raw_services = nullptr;
    result = locator->ConnectServer(bstr(L"ROOT\\WMI").get(), nullptr, nullptr, nullptr, 0, nullptr,
                                    nullptr, &raw_services);
    if (FAILED(result)) return wmi_error(result, "connecting to WMI");
    ComPtr<IWbemServices> services(raw_services);

    result = CoSetProxyBlanket(services.get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr,
                               RPC_C_AUTHN_LEVEL_CALL, RPC_C_IMP_LEVEL_IMPERSONATE, nullptr,
                               EOAC_NONE);
    if (FAILED(result)) return wmi_error(result, "connecting to WMI");
    return services;
}

/// WMI names an instance after the PnP path with a suffix such as "_0".
bool names_instance(std::wstring_view wmi_name, std::wstring_view instance) {
    return wmi_name.size() > instance.size() && wmi_name[instance.size()] == L'_' &&
           CompareStringOrdinal(wmi_name.data(), static_cast<int>(instance.size()), instance.data(),
                                static_cast<int>(instance.size()), TRUE) == CSTR_EQUAL;
}

Result<ComPtr<IWbemClassObject>> find(IWbemServices& services, const wchar_t* query,
                                      std::wstring_view instance) {
    IEnumWbemClassObject* raw_rows = nullptr;
    HRESULT result = services.ExecQuery(bstr(L"WQL").get(), bstr(query).get(),
                                        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
                                        nullptr, &raw_rows);
    if (FAILED(result)) return wmi_error(result, "looking up the laptop screen");
    const ComPtr<IEnumWbemClassObject> rows(raw_rows);

    while (true) {
        IWbemClassObject* raw_row = nullptr;
        ULONG count = 0;
        result = rows->Next(static_cast<LONG>(WBEM_INFINITE), 1, &raw_row, &count);
        if (FAILED(result)) return wmi_error(result, "looking up the laptop screen");
        if (count == 0) break;
        ComPtr<IWbemClassObject> row(raw_row);
        Variant name;
        if (SUCCEEDED(row->Get(L"InstanceName", 0, &name.value, nullptr, nullptr)) &&
            name.value.vt == VT_BSTR && names_instance(name.value.bstrVal, instance)) {
            return row;
        }
    }
    return std::unexpected(
        Error{Errc::not_supported, {}, "Windows offers no brightness control for this screen"});
}

class LaptopPanel final : public Device {
public:
    LaptopPanel(std::wstring instance, Identity identity)
        : instance_(std::move(instance)), identity_(std::move(identity)) {}

    const Identity& identity() const noexcept override { return identity_; }
    MonitorKind kind() const noexcept override { return MonitorKind::built_in; }

    Result<std::string> capabilities() override { return only_brightness(); }

    Result<VcpValue> read(std::uint8_t code) override {
        if (code != vcp::brightness) return only_brightness();
        const ComScope com;
        if (FAILED(com.error())) return wmi_error(com.error(), "starting COM");
        const auto services = connect();
        if (!services) return std::unexpected(services.error());
        const auto row = find(**services, L"SELECT * FROM WmiMonitorBrightness", instance_);
        if (!row) return std::unexpected(row.error());

        Variant current;
        const HRESULT result = (*row)->Get(L"CurrentBrightness", 0, &current.value, nullptr, nullptr);
        if (FAILED(result)) return wmi_error(result, "reading the brightness");
        if (current.value.vt != VT_UI1) {
            return std::unexpected(
                Error{Errc::communication_failed, {}, "WMI returned an unexpected brightness type"});
        }
        return VcpValue{current.value.bVal, 100};  // WMI brightness is already a percentage
    }

    Result<void> write(std::uint8_t code, std::uint16_t value) override {
        if (code != vcp::brightness) return only_brightness();
        const ComScope com;
        if (FAILED(com.error())) return wmi_error(com.error(), "starting COM");
        const auto services = connect();
        if (!services) return std::unexpected(services.error());
        const auto row = find(**services, L"SELECT * FROM WmiMonitorBrightnessMethods", instance_);
        if (!row) return std::unexpected(row.error());
        const HRESULT result = set_brightness(**services, **row, static_cast<BYTE>(value));
        if (FAILED(result)) return wmi_error(result, "changing the brightness");
        return {};
    }

private:
    static std::unexpected<Error> only_brightness() {
        return std::unexpected(
            Error{Errc::not_supported, {}, "a laptop screen supports brightness only"});
    }

    static HRESULT set_brightness(IWbemServices& services, IWbemClassObject& row, BYTE percent) {
        Variant path;
        HRESULT result = row.Get(L"__PATH", 0, &path.value, nullptr, nullptr);
        if (FAILED(result)) return result;
        if (path.value.vt != VT_BSTR) return E_UNEXPECTED;

        IWbemClassObject* raw = nullptr;
        result = services.GetObject(bstr(L"WmiMonitorBrightnessMethods").get(), 0, nullptr, &raw,
                                    nullptr);
        if (FAILED(result)) return result;
        const ComPtr<IWbemClassObject> definition(raw);

        const Bstr method = bstr(L"WmiSetBrightness");
        result = definition->GetMethod(method.get(), 0, &raw, nullptr);
        if (FAILED(result)) return result;
        const ComPtr<IWbemClassObject> signature(raw);

        result = signature->SpawnInstance(0, &raw);
        if (FAILED(result)) return result;
        const ComPtr<IWbemClassObject> arguments(raw);

        Variant timeout;  // seconds; WMI takes uint32 as VT_I4
        timeout.value.vt = VT_I4;
        timeout.value.lVal = 0;
        result = arguments->Put(L"Timeout", 0, &timeout.value, 0);
        if (FAILED(result)) return result;

        Variant brightness;
        brightness.value.vt = VT_UI1;
        brightness.value.bVal = percent;
        result = arguments->Put(L"Brightness", 0, &brightness.value, 0);
        if (FAILED(result)) return result;

        return services.ExecMethod(path.value.bstrVal, method.get(), 0, nullptr, arguments.get(),
                                   nullptr, nullptr);
    }

    std::wstring instance_;
    Identity identity_;
};

}  // namespace

std::unique_ptr<Device> make_laptop_panel(std::wstring instance, Identity identity) {
    return std::make_unique<LaptopPanel>(std::move(instance), std::move(identity));
}

}  // namespace vcpilot::detail::windows
