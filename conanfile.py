from conan import ConanFile
from conan.errors import ConanInvalidConfiguration
from conan.tools.build import check_min_cppstd
from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain, cmake_layout


class LibvcpilotConan(ConanFile):
    name = "libvcpilot"
    version = "0.1.0"
    description = "Control monitors from C++: power, brightness, contrast, volume and input"
    license = "MIT"
    topics = ("monitor", "display", "ddc-ci", "mccs", "vcp", "brightness")
    package_type = "library"
    settings = "os", "arch", "compiler", "build_type"
    options = {"shared": [True, False], "fPIC": [True, False]}
    default_options = {"shared": False, "fPIC": True}
    implements = ["auto_shared_fpic"]
    exports_sources = "CMakeLists.txt", "LICENSE", "cmake/*", "include/*", "src/*"

    def layout(self):
        cmake_layout(self)

    def validate(self):
        if self.settings.os != "Windows":
            raise ConanInvalidConfiguration(f"libvcpilot has no {self.settings.os} backend yet")
        check_min_cppstd(self, 23)

    def generate(self):
        toolchain = CMakeToolchain(self)
        toolchain.cache_variables["VCPILOT_BUILD_TESTS"] = False
        toolchain.generate()
        CMakeDeps(self).generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self):
        CMake(self).install()

    def package_info(self):
        self.cpp_info.set_property("cmake_file_name", "vcpilot")
        self.cpp_info.set_property("cmake_target_name", "vcpilot::vcpilot")
        self.cpp_info.libs = ["vcpilot"]
        if self.options.shared:
            self.cpp_info.defines = ["VCPILOT_SHARED"]
        else:
            self.cpp_info.system_libs = [
                "dxva2", "user32", "advapi32", "ole32", "oleaut32", "wbemuuid",
            ]
