FetchContent_Declare(
    raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG 5.5
)

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(raylib)


file(GLOB_RECURSE ENGINE_SOURCES
CONFIGURE_DEPENDS
    src/*.cpp
)

add_executable(engine
    ${ENGINE_SOURCES}
)

target_include_directories(engine
PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/includes
)

# ASan only in Debug (the project's default when CMAKE_BUILD_TYPE isn't
# set — see top-level CMakeLists.txt): it's a real per-access cost on the
# physics hot path (sparse_array lookups, spatial-grid rebuilds every
# frame), measured at ~2-3x on its own — stacked with Debug's own lack of
# optimization, ~20x slower overall than a Release build at a few hundred
# entities. Build with -DCMAKE_BUILD_TYPE=Release (a separate build
# directory is simplest) to test real frame times or to ship, at the cost
# of losing ASan's use-after-free/overflow detection for that build.
target_compile_options(engine PRIVATE -g $<$<CONFIG:Debug>:-fsanitize=address>)
# -rdynamic: export the engine's own symbols so game/renderer .so plugins
# loaded via dlopen (content, graphics) can resolve references to
# engine-side code (e.g. renderer::Color's static members) at load time.
target_link_options(engine PRIVATE -rdynamic $<$<CONFIG:Debug>:-fsanitize=address>)

target_link_libraries(engine
    PUBLIC
        glm
)

target_compile_features(engine
    PRIVATE
        cxx_std_20
)

set_target_properties(engine PROPERTIES
    OUTPUT_NAME solypengine
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}
)


add_library(game_headers INTERFACE)

target_include_directories(game_headers
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/includes
        ${CMAKE_CURRENT_SOURCE_DIR}/includes/game
        ${CMAKE_CURRENT_SOURCE_DIR}/includes/graphics
        ${CMAKE_CURRENT_SOURCE_DIR}/includes/ecs
)
