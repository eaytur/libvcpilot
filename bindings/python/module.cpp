#include <vcpilot/vcpilot.hpp>

#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>

#include <exception>
#include <string>
#include <type_traits>
#include <utility>

namespace nb = nanobind;
using namespace vcpilot;

namespace {

struct Failure {
    Error error;
};

/// Runs a library call without blocking other Python threads, and throws on
/// failure so that Python sees an exception.
template <class Call>
auto run(Call call) {
    auto result = [&] {
        const nb::gil_scoped_release release;
        return call();
    }();
    if (!result) throw Failure{std::move(result.error())};
    if constexpr (!std::is_void_v<typename decltype(result)::value_type>) {
        return std::move(*result);
    }
}

void raise_failure(const std::exception_ptr& pointer, void* type) {
    try {
        std::rethrow_exception(pointer);
    } catch (const Failure& failure) {
        const nb::handle error_type(static_cast<PyObject*>(type));
        std::string text = failure.error.message;
        if (failure.error.system) text += " (" + failure.error.system.message() + ")";
        nb::object exception = error_type(text);
        exception.attr("code") = nb::cast(failure.error.code);
        exception.attr("system_code") = failure.error.system.value();
        PyErr_SetObject(error_type.ptr(), exception.ptr());
    }
}

}  // namespace

NB_MODULE(vcpilot, m) {
    m.doc() = "Control monitors: power, brightness, contrast, volume and input.";

    nb::enum_<Errc>(m, "Errc")
        .value("not_supported", Errc::not_supported)
        .value("invalid_argument", Errc::invalid_argument)
        .value("monitor_gone", Errc::monitor_gone)
        .value("access_denied", Errc::access_denied)
        .value("communication_failed", Errc::communication_failed)
        .value("system_failure", Errc::system_failure);

    nb::enum_<Feature>(m, "Feature")
        .value("brightness", Feature::brightness)
        .value("contrast", Feature::contrast)
        .value("volume", Feature::volume)
        .value("input", Feature::input)
        .value("power", Feature::power)
        .value("raw_vcp", Feature::raw_vcp);

    nb::enum_<MonitorKind>(m, "MonitorKind")
        .value("external", MonitorKind::external)
        .value("built_in", MonitorKind::built_in);

    PyObject* error = PyErr_NewException("vcpilot.Error", PyExc_RuntimeError, nullptr);
    m.attr("Error") = nb::handle(error);
    nb::register_exception_translator(raise_failure, error);

    nb::class_<VcpValue>(m, "VcpValue")
        .def_ro("current", &VcpValue::current)
        .def_ro("maximum", &VcpValue::maximum);

    nb::class_<Monitor>(m, "Monitor")
        .def_prop_ro("id", [](const Monitor& self) { return self.info().id; })
        .def_prop_ro("manufacturer", [](const Monitor& self) { return self.info().manufacturer; })
        .def_prop_ro("model", [](const Monitor& self) { return self.info().model; })
        .def_prop_ro("serial", [](const Monitor& self) { return self.info().serial; })
        .def_prop_ro("kind", [](const Monitor& self) { return self.info().kind; })
        .def("__repr__",
             [](const Monitor& self) {
                 return "<vcpilot.Monitor " + self.info().id + " \"" + self.info().model + "\">";
             })
        .def("supports", [](const Monitor& self, Feature feature) {
            return run([&] { return self.supports(feature); });
        }, nb::arg("feature"))
        .def_prop_rw("brightness",
            [](const Monitor& self) { return run([&] { return self.brightness(); }); },
            [](Monitor& self, int percent) { run([&] { return self.set_brightness(percent); }); })
        .def_prop_rw("contrast",
            [](const Monitor& self) { return run([&] { return self.contrast(); }); },
            [](Monitor& self, int percent) { run([&] { return self.set_contrast(percent); }); })
        .def_prop_rw("volume",
            [](const Monitor& self) { return run([&] { return self.volume(); }); },
            [](Monitor& self, int percent) { run([&] { return self.set_volume(percent); }); })
        .def_prop_rw("input",
            [](const Monitor& self) { return run([&] { return self.input(); }); },
            [](Monitor& self, std::uint8_t source) { run([&] { return self.set_input(source); }); })
        .def("standby", [](Monitor& self) { run([&] { return self.standby(); }); })
        .def("power_off", [](Monitor& self) { run([&] { return self.power_off(); }); })
        .def("power_on", [](Monitor& self) { run([&] { return self.power_on(); }); })
        .def("read_raw_vcp", [](const Monitor& self, std::uint8_t code) {
            return run([&] { return self.read_raw_vcp(code); });
        }, nb::arg("code"))
        .def("write_raw_vcp", [](Monitor& self, std::uint8_t code, std::uint16_t value) {
            run([&] { return self.write_raw_vcp(code, value); });
        }, nb::arg("code"), nb::arg("value"));

    m.def("list_monitors", [](int retries) {
        // A list built by hand, because Monitor can be moved but not copied.
        auto monitors = run([&] { return list_monitors({.retries = retries}); });
        nb::list result;
        for (auto& monitor : monitors) result.append(nb::cast(std::move(monitor)));
        return result;
    }, nb::arg("retries") = Options{}.retries);
}
