find_package(Python 3.9 REQUIRED COMPONENTS Interpreter Development.Module)
execute_process(
    COMMAND ${Python_EXECUTABLE} -m nanobind --cmake_dir
    OUTPUT_VARIABLE nanobind_ROOT OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
find_package(nanobind CONFIG REQUIRED)

# On a platform without a backend this uses simulated monitors, which is enough
# to check the module and the hardware test script themselves.
if(TARGET vcpilot)
    set(library vcpilot)
else()
    set(library vcpilot_fake)
endif()

nanobind_add_module(vcpilot_python module.cpp)
set_target_properties(vcpilot_python PROPERTIES OUTPUT_NAME vcpilot)
target_link_libraries(vcpilot_python PRIVATE ${library})
