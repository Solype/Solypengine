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

# Headless tests of the protocol, the sessions, the transports (the
# in-memory one, and UDP over loopback) and replication between two
# registries: no window, no plugin loading. Built with the ECS core
# sources, like ecs_tests. `ctest --test-dir build`, or run the binary
# directly.
file(GLOB NETWORK_CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/net/*.cpp)
file(GLOB NETWORK_ECS_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/engine/src/ecs/*.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/ecs/ThreadPool/*.cpp)
add_executable(network_tests
    tests/network_tests.cpp
    ${NETWORK_CORE_SOURCES}
    ${NETWORK_ECS_SOURCES}
    ${CMAKE_SOURCE_DIR}/engine/src/components/Transform.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/components/GlobalTransform.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/graphics/Color.cpp
)
target_include_directories(network_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/includes
    ${CMAKE_SOURCE_DIR}/engine/includes)
target_link_libraries(network_tests PRIVATE asio glm)
target_compile_features(network_tests PRIVATE cxx_std_20)
target_compile_options(network_tests PRIVATE ${SOLYPENGINE_ASAN})
target_link_options(network_tests PRIVATE ${SOLYPENGINE_ASAN})
if(WIN32)
    target_compile_definitions(network_tests PRIVATE _WIN32_WINNT=0x0A00)
endif()
add_test(NAME network COMMAND network_tests)
