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
)

target_link_libraries(bullethell
    PRIVATE
        game_headers
        glm
)

# Ship assets alongside the game's own .so, not the source tree — a real
# deployment only has ./games, not bullethell/.
# Robot.glb: raylib's example robot (examples/models/resources, CC0).
file(COPY
    ${CMAKE_CURRENT_SOURCE_DIR}/BrittleArcher.png
    ${CMAKE_CURRENT_SOURCE_DIR}/Background.jpg
    ${CMAKE_CURRENT_SOURCE_DIR}/Robot.glb
    DESTINATION ${CMAKE_SOURCE_DIR}/games
)
