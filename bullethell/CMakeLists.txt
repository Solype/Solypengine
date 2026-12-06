file(GLOB_RECURSE BULLETHELL_SOURCES
    CONFIGURE_DEPENDS
    src/*.cpp
)

add_library(bullethell SHARED
    ${BULLETHELL_SOURCES}
)

target_include_directories(bullethell
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/includes
)

target_compile_features(bullethell
    PUBLIC
        cxx_std_20
)

set_target_properties(bullethell PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/games
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/games
    # Finds the plugins it links against in ./plugins at load time (Linux;
    # on Windows the engine adds ./plugins to the DLL search path).
    BUILD_RPATH "$ORIGIN/../plugins"
)

# Plugins (plugins/) the game uses: linking gives it their headers
# (components, systems, resources) and code. Also listed in
# BulletHellGame's GameInterface::plugins, so the engine refuses to start
# the game without them.
target_link_libraries(bullethell
    PRIVATE
        game_headers
        glm
        physics
        network
)

# Ship assets alongside the game's own .so, not the source tree — a real
# deployment only has ./games, not bullethell/.
# Robot.glb: raylib's example robot (examples/models/resources, CC0).
file(COPY
    ${CMAKE_CURRENT_SOURCE_DIR}/Robot.glb
    DESTINATION ${CMAKE_SOURCE_DIR}/games
)

# Game shaders: shipped in ./games/shaders; Debug builds point the game at
# the source files instead, so the renderer's hot reload picks up edits
# made here (same arrangement as the engine's graphics/shaders).
set(BULLETHELL_SHADERS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/dissolve.fs)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${BULLETHELL_SHADERS})
file(COPY ${BULLETHELL_SHADERS} DESTINATION ${CMAKE_SOURCE_DIR}/games/shaders)
target_compile_definitions(bullethell PRIVATE
    BULLETHELL_SHADER_DIR="$<IF:$<CONFIG:Debug>,${CMAKE_CURRENT_SOURCE_DIR}/shaders,./games/shaders>"
)
