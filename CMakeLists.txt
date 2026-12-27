cmake_minimum_required(VERSION 3.25)
project(vcpilot VERSION 0.1.0 LANGUAGES CXX
        DESCRIPTION "Control monitors from C++: power, brightness, contrast, volume and input")

include(CMakePackageConfigHelpers)
include(GNUInstallDirs)

option(BUILD_SHARED_LIBS "Build a shared library" OFF)
option(VCPILOT_BUILD_TESTS "Build the unit tests" ${PROJECT_IS_TOP_LEVEL})
option(VCPILOT_BUILD_PYTHON "Build the Python module" OFF)
option(VCPILOT_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

set(core_sources
    src/core/capabilities.cpp
    src/core/edid.cpp
    src/core/monitor.cpp
    src/core/monitor_id.cpp)

# One branch per platform. Each lists the files that define enumerate_devices()
# and the system libraries they need.
if(WIN32)
    set(backend_sources
        src/backend/windows/backend.cpp
        src/backend/windows/external_monitor.cpp
        src/backend/windows/laptop_panel.cpp
        src/backend/windows/win_error.cpp)
    set(backend_libraries dxva2 user32 advapi32 ole32 oleaut32 wbemuuid)
elseif(VCPILOT_BUILD_TESTS OR VCPILOT_BUILD_PYTHON)
    message(STATUS "vcpilot: no backend for ${CMAKE_SYSTEM_NAME} yet, using simulated monitors only")
else()
    message(FATAL_ERROR "vcpilot: no backend for ${CMAKE_SYSTEM_NAME} yet")
endif()

function(vcpilot_configure target)
    target_compile_features(${target} PUBLIC cxx_std_23)
    set_target_properties(${target} PROPERTIES
        CXX_EXTENSIONS OFF
        POSITION_INDEPENDENT_CODE ON
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON)
    target_include_directories(${target}
        PUBLIC
            $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
            $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        PRIVATE ${PROJECT_SOURCE_DIR}/src)
    vcpilot_warnings(${target})
endfunction()

function(vcpilot_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8
            $<$<BOOL:${VCPILOT_WARNINGS_AS_ERRORS}>:/WX>)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic
            $<$<BOOL:${VCPILOT_WARNINGS_AS_ERRORS}>:-Werror>)
    endif()
endfunction()

if(backend_sources)
    add_library(vcpilot ${core_sources} ${backend_sources})
    add_library(vcpilot::vcpilot ALIAS vcpilot)
    vcpilot_configure(vcpilot)
    target_link_libraries(vcpilot PRIVATE ${backend_libraries})
    if(WIN32)
        target_compile_definitions(vcpilot PRIVATE _WIN32_WINNT=0x0A00)
    endif()
    if(BUILD_SHARED_LIBS)
        target_compile_definitions(vcpilot PUBLIC VCPILOT_SHARED PRIVATE VCPILOT_BUILDING)
    endif()

    install(TARGETS vcpilot EXPORT vcpilot-targets)
    install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/libvcpilot)
    set(package_dir ${CMAKE_INSTALL_LIBDIR}/cmake/vcpilot)
    install(EXPORT vcpilot-targets NAMESPACE vcpilot:: DESTINATION ${package_dir})
    write_basic_package_version_file(vcpilot-config-version.cmake COMPATIBILITY SameMinorVersion)
    install(FILES cmake/vcpilot-config.cmake ${PROJECT_BINARY_DIR}/vcpilot-config-version.cmake
            DESTINATION ${package_dir})
endif()

# The same core with simulated monitors. Never installed.
if(VCPILOT_BUILD_TESTS OR (VCPILOT_BUILD_PYTHON AND NOT TARGET vcpilot))
    add_library(vcpilot_fake STATIC ${core_sources} tests/fake/fake.cpp)
    vcpilot_configure(vcpilot_fake)
    target_include_directories(vcpilot_fake PUBLIC src tests)
endif()

if(VCPILOT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests/unit)
endif()

if(VCPILOT_BUILD_PYTHON)
    add_subdirectory(bindings/python)
endif()
