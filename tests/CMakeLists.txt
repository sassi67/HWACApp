find_package(GTest CONFIG REQUIRED)

add_executable(HwcHeaderTests HwcHeaderTests.cpp)
target_compile_definitions(HwcHeaderTests PRIVATE UNICODE _UNICODE)
target_link_libraries(HwcHeaderTests PRIVATE GTest::gtest winhttp)

# Not linked, but the test needs the module built (HWC loads it at run time).
add_dependencies(HwcHeaderTests MyHeaderModule)

# applicationHost.config: fill in the wwwroot path now, then the module DLL path per configuration
# (Debug/Release), and write it next to the test executable.
file(TO_NATIVE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/wwwroot" HWC_WWWROOT)
set(HWC_MODULE_DLL "$<SHELL_PATH:$<TARGET_FILE:MyHeaderModule>>")
configure_file(applicationHost.config.in "${CMAKE_CURRENT_BINARY_DIR}/applicationHost.config.gen" @ONLY)
file(GENERATE
    OUTPUT "$<TARGET_FILE_DIR:HwcHeaderTests>/applicationHost.config"
    INPUT  "${CMAKE_CURRENT_BINARY_DIR}/applicationHost.config.gen")
file(GENERATE
    OUTPUT "$<TARGET_FILE_DIR:HwcHeaderTests>/root.web.config"
    INPUT  "${CMAKE_CURRENT_SOURCE_DIR}/root.web.config")

# Make F5 in Visual Studio start the tests (debug the module from there).
set_property(DIRECTORY "${PROJECT_SOURCE_DIR}" PROPERTY VS_STARTUP_PROJECT HwcHeaderTests)

include(GoogleTest)
gtest_discover_tests(HwcHeaderTests)
