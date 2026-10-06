cmake_minimum_required(VERSION 3.20)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Every game/renderer plugin (bullethell, graphics) is a shared library, and
# static deps like raylib must be built as position-independent code to be
# linkable into one. Set before FetchContent so raylib/glm pick it up too.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(FetchContent)

FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG        1.0.1
)
FetchContent_MakeAvailable(glm)



project(MyEngine
    VERSION 1.0
    LANGUAGES CXX
)

# Default to Debug (keeps AddressSanitizer on, see engine/CMakeLists.txt)
# when nothing was requested, same as before this existed — every target
# was silently built with no optimization flag at all otherwise, since
# CMake only injects CMAKE_CXX_FLAGS_<CONFIG> (Release's -O3, Debug's
# plain -g) when CMAKE_BUILD_TYPE is actually set to one of them. Pass
# -DCMAKE_BUILD_TYPE=Release (a separate build directory is simplest, e.g.
# `cmake -B build-release -DCMAKE_BUILD_TYPE=Release`) to build every
# target at -O3 and drop ASan from engine, for perf testing or shipping.
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()
set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Headless test executables register themselves with add_test (ctest).
enable_testing()

# The old 2D demo game (content/) lives in ./unused now, out of the build
# and out of git: with two game plugins in ./games, the launcher prompts
# to pick one every run.
# OFF = without the graphics library: no raylib download/build and no
# renderer plugin (./renderers), only the engine, the games and the
# headless tests — what `./build.sh test` uses. The engine itself can't
# run a game without a renderer.
option(SOLYPENGINE_GRAPHICS "Build the raylib renderer plugin" ON)

add_subdirectory(bullethell)
add_subdirectory(engine)
if(SOLYPENGINE_GRAPHICS)
    add_subdirectory(graphics)
endif()
