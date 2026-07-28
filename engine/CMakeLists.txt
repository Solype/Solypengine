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
    ${CMAKE_CURRENT_SOURCE_DIR}/includes/public
    ${CMAKE_CURRENT_SOURCE_DIR}/includes/private
)

target_compile_options(engine PRIVATE -fsanitize=address -g)
target_link_options(engine PRIVATE -fsanitize=address)

target_link_libraries(engine
    PUBLIC
        raylib
        glm
)

target_compile_features(engine
    PRIVATE
        cxx_std_20
)

set_target_properties(engine PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)


add_library(engine_headers INTERFACE)

target_include_directories(engine_headers
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/includes/public
)
