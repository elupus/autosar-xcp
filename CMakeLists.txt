cmake_minimum_required(VERSION 3.14)
project(autosar-xcp LANGUAGES C)

add_subdirectory(source)

option(XCP_BUILD_TESTS "Build the host unit tests" ON)
option(XCP_BUILD_DEMO  "Build the host demo slave (POSIX sockets)" OFF)

if(XCP_BUILD_TESTS)
    enable_testing()
    add_subdirectory(test)
endif()

if(XCP_BUILD_DEMO)
    add_subdirectory(tools/XcpDemoSlave)
endif()
