file(GLOB_RECURSE CONTENT_SOURCES
    CONFIGURE_DEPENDS
    src/*.cpp
)

add_library(content SHARED
    ${CONTENT_SOURCES}
)

target_include_directories(content
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/includes
)

target_compile_features(content
    PUBLIC
        cxx_std_20
)

set_target_properties(content PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/games
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/games
)

target_link_libraries(content
    PRIVATE
        game_headers
        glm
)

# Ship assets alongside the game's own .so, not the source tree — a real
# deployment only has ./games, not content/.
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/grand_project-wonders-of-the-earth-550792.mp3
    DESTINATION ${CMAKE_SOURCE_DIR}/games
)
