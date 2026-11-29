# Host demo slave: the XCP module with XCP on Ethernet over UDP and simulated
# signals, to measure with an XCP master without an ECU.
# The AUTOSAR headers come from the test stubs.

add_executable(xcp_demo_slave Xcp_DemoSlave.c)
target_link_libraries(xcp_demo_slave PRIVATE xcp::core xcp::eth m)
target_include_directories(xcp_demo_slave PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/test/stubs
)
target_compile_definitions(xcp_demo_slave PRIVATE _GNU_SOURCE)
target_compile_options(xcp_demo_slave PRIVATE -Wall -Wextra -Wno-unused-parameter)
