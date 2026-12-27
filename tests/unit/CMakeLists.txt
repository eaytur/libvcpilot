find_package(Catch2 3 QUIET)
if(NOT Catch2_FOUND)
    include(FetchContent)
    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.8.1
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
endif()
include(Catch)

find_package(Threads REQUIRED)

add_executable(vcpilot_unit_tests monitor_test.cpp parsing_test.cpp)
target_link_libraries(vcpilot_unit_tests PRIVATE vcpilot_fake Catch2::Catch2WithMain Threads::Threads)
vcpilot_warnings(vcpilot_unit_tests)
catch_discover_tests(vcpilot_unit_tests)
