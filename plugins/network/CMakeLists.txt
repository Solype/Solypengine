# The network layer as a plugin (see NetworkPlan.md, stage 1): UDP
# transport on standalone Asio, an in-memory one for the tests, a
# bad-network simulator, acks, a reliable ordered channel and sessions,
# behind the net::Network resource. Games link against it to send and read
# messages (see bullethell/CMakeLists.txt).
solypengine_add_plugin(network)
target_link_libraries(network PRIVATE asio)

# Asio needs the Windows version it targets (Windows 10).
if(WIN32)
    target_compile_definitions(network PRIVATE _WIN32_WINNT=0x0A00)
endif()

# Headless tests of the protocol, the sessions and the transports (the
# in-memory one, and UDP over loopback): no window, no ECS, no plugin
# loading. `ctest --test-dir build`, or run the binary directly.
file(GLOB NETWORK_CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/net/*.cpp)
add_executable(network_tests
    tests/network_tests.cpp
    ${NETWORK_CORE_SOURCES}
)
target_include_directories(network_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/includes)
target_link_libraries(network_tests PRIVATE asio)
target_compile_features(network_tests PRIVATE cxx_std_20)
target_compile_options(network_tests PRIVATE ${SOLYPENGINE_ASAN})
target_link_options(network_tests PRIVATE ${SOLYPENGINE_ASAN})
if(WIN32)
    target_compile_definitions(network_tests PRIVATE _WIN32_WINNT=0x0A00)
endif()
add_test(NAME network COMMAND network_tests)
