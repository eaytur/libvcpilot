# libvcpilot

A C++23 library that controls your monitors: power, brightness, contrast,
speaker volume and input source. VCP stands for Virtual Control Panel, the
standard set of settings that monitors expose over the video cable (DDC/CI).

Windows 11 is supported. The code is laid out for a Linux backend, which does
not exist yet.

```cpp
#include <vcpilot/vcpilot.hpp>
#include <iostream>

int main() {
    auto monitors = vcpilot::list_monitors();
    if (!monitors) {
        std::cerr << monitors.error().message << '\n';
        return 1;
    }
    for (auto& monitor : *monitors) {
        std::cout << monitor.info().id << "  " << monitor.info().model << '\n';
        if (auto done = monitor.set_brightness(40); !done) {
            std::cerr << "  " << done.error().message << '\n';
        }
    }
}
```

## Use it

With Conan 2, add `libvcpilot/0.1.0` to your requirements. Then in CMake:

```cmake
find_package(vcpilot REQUIRED)
target_link_libraries(app PRIVATE vcpilot::vcpilot)
```

To create the package from this repository:

```
conan create . -s compiler.cppstd=23
conan create . -s compiler.cppstd=23 -o "libvcpilot/*:shared=True"
```

It needs CMake 3.25 and a compiler with `std::expected`: Visual Studio 2022,
GCC 13 or Clang 19, or anything newer.

## What to know

- **Laptop screens** support brightness only. Everything else returns
  `not_supported`. A screen that is turned off, for example by a closed lid, is not listed.
- **WARNING: power commands can hang a monitor.** After `standby()` or
  `power_off()` some monitors cannot be woken by software, and some stop
  reacting even to their own button. Cut the monitor's power at the wall for a
  few minutes to reset it. Do not send commands to a monitor while it is dark.
- **A dark monitor may disappear.** Some monitors disconnect from Windows in
  standby or when off. Calls then return `monitor_gone` until it is back; the
  same `Monitor` object keeps working afterwards.
- **Calls block**, often for tens of milliseconds, and for about two seconds when
  a monitor does not answer and the library retries. In a UI, call from a worker
  thread. Commands to the same monitor take turns.
- **The first power command is slower**, because it reads the monitor's list of
  capabilities. A program that must be quick, for example during shutdown,
  should call `supports(Feature::power)` when it starts.
- **`write_raw_vcp()` is unchecked** and can reach factory reset and vendor
  settings.
- **IDs** look like `DEL-40F1-SERIAL`. When two monitors would get the same ID,
  the connection is added, as in `DEL-40F1@5&abc&0&UID4352`.
- **Duplicate mode:** when Windows does not report one control handle per
  duplicated monitor, those external monitors are not listed.
- **If a monitor does not respond**, check that DDC/CI is turned on in its own
  menu. Docks and KVM switches can also block it.

## Develop

```
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
```

The unit tests use simulated monitors, so they run on Windows and Linux.

### Hardware tests

These change real settings, so they only run when you start them. Run them
before each release.

In the "Developer Command Prompt for VS":

```bat
py -m venv build\venv
build\venv\Scripts\activate.bat
python -m pip install nanobind pytest
cmake --preset python -DPython_EXECUTABLE=%CD:\=/%/build/venv/Scripts/python.exe
cmake --build --preset python
set PYTHONPATH=build/python/bindings/python/Release
python -m pytest tests/hardware -v
```

`Python_EXECUTABLE` matters when several Python versions are installed, because
CMake may otherwise pick one that does not have nanobind.

By default they change brightness, contrast and volume slightly and put them
back. These options go further:

| Option | Effect |
| --- | --- |
| `--switch-input 0x11` | Switch to HDMI 1 and back |

### Add a platform

1. Implement `Device` and `enumerate_devices()` from `src/core/device.hpp` in
   `src/backend/<platform>/`.
2. Add a branch to the platform list in `CMakeLists.txt`.
3. Allow the platform in `validate()` in `conanfile.py`, and list its system
   libraries in `package_info()`.

The core already does percentages, support checks, retries and locking, and
`src/core/edid.hpp` reads a monitor's identity.

## Licence

MIT
