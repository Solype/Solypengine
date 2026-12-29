# Steam as a plugin: friends join and are invited through it, and the network
# plugin reaches players by their Steam account (no address, no port to open).
# Nothing of Valve's is here nor needed to build: libsteam_api is looked for
# when the game starts, and without it this plugin does nothing. See
# includes/steam/Api.hpp.
solypengine_add_plugin(steam DEPENDS network)
target_link_libraries(steam PRIVATE ${CMAKE_DL_LIBS})

# The same against a stand-in for Steam's library, whose "users" talk through
# local sockets: no Steam, no account.
if(UNIX AND NOT APPLE)
    add_library(mock_steam MODULE tests/mock_steam.cpp)
    target_compile_features(mock_steam PRIVATE cxx_std_20)
    file(GLOB STEAM_NETWORK_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/plugins/network/src/net/*.cpp)
    file(GLOB STEAM_ECS_SOURCES CONFIGURE_DEPENDS
        ${CMAKE_SOURCE_DIR}/engine/src/ecs/*.cpp
        ${CMAKE_SOURCE_DIR}/engine/src/ecs/ThreadPool/*.cpp)
    add_executable(steam_tests
        tests/steam_tests.cpp
        src/Api.cpp
        ${STEAM_NETWORK_SOURCES}
        ${STEAM_ECS_SOURCES}
        ${CMAKE_SOURCE_DIR}/engine/src/components/Transform.cpp
        ${CMAKE_SOURCE_DIR}/engine/src/components/GlobalTransform.cpp
        ${CMAKE_SOURCE_DIR}/engine/src/graphics/Color.cpp)
    target_include_directories(steam_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/includes
        ${CMAKE_SOURCE_DIR}/plugins/network/includes
        ${CMAKE_SOURCE_DIR}/engine/includes)
    target_link_libraries(steam_tests PRIVATE asio glm ${CMAKE_DL_LIBS})
    target_compile_features(steam_tests PRIVATE cxx_std_20)
    target_compile_options(steam_tests PRIVATE ${SOLYPENGINE_ASAN})
    target_link_options(steam_tests PRIVATE ${SOLYPENGINE_ASAN})
    add_test(NAME steam COMMAND steam_tests $<TARGET_FILE:mock_steam>)
endif()
