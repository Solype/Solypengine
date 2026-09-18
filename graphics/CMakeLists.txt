file(GLOB_RECURSE GRAPHICS_SOURCES
    CONFIGURE_DEPENDS
    src/*.cpp
)

# STATIC for now and linked directly into the engine executable — same
# shape as content (own includes/src, an extern "C" starter() entry point)
# so switching to SHARED + DLLoader later is a one-line change, not a
# restructure.
add_library(graphics STATIC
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
