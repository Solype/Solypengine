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

target_compile_options(engine PRIVATE -fsanitize=address -g)
# -rdynamic: export the engine's own symbols so game/renderer .so plugins
# loaded via dlopen (content, and later graphics) can resolve references
# to engine-side code (e.g. renderer::Color's static members) at load time.
target_link_options(engine PRIVATE -fsanitize=address -rdynamic)

target_link_libraries(engine
    PUBLIC
        raylib
        glm
        graphics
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
