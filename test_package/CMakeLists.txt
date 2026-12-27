cmake_minimum_required(VERSION 3.25)
project(example LANGUAGES CXX)

find_package(vcpilot CONFIG REQUIRED)
add_executable(example example.cpp)
target_link_libraries(example PRIVATE vcpilot::vcpilot)
target_compile_features(example PRIVATE cxx_std_23)
