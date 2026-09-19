file(GLOB_RECURSE GRAPHICS_SOURCES
    CONFIGURE_DEPENDS
    src/*.cpp
)

# A real plugin now: SHARED, dlopen'd by Core at startup via
# DLLoader<renderer::IRenderer> (see engine/src/Core.cpp), same as content
# is for the game. Its own starter() entry point is in src/main.cpp.
add_library(graphics SHARED
    ${GRAPHICS_SOURCES}
)

target_include_directories(graphics
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/includes
)

target_link_libraries(graphics
    PUBLIC
        raylib
        glm
    PRIVATE
        game_headers
)

target_compile_features(graphics
    PUBLIC
        cxx_std_20
)

set_target_properties(graphics PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/renderers
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/renderers
)
