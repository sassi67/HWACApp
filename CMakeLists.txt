cmake_minimum_required(VERSION 3.20)
project(MyHeaderModule LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_subdirectory(module)

option(MYHEADER_BUILD_TESTS "Build the Hostable Web Core integration tests (needs GoogleTest)" ON)
if(MYHEADER_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
