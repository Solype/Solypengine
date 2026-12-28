cmake_minimum_required(VERSION 3.20)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Every game/renderer plugin (bullethell, graphics) is a shared library, and
# static deps like raylib must be built as position-independent code to be
# linkable into one. Set before FetchContent so raylib/glm pick it up too.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(FetchContent)
# glm and raylib still ask for CMake < 3.10, which CMake 4 warns about at
# every configure: they are read as asking for 3.10 (their behavior is the
# same there). Ours asks for more, so this only touches them.
set(CMAKE_POLICY_VERSION_MINIMUM 3.10)

FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG        1.0.1
)
FetchContent_MakeAvailable(glm)

# Standalone Asio (no Boost), header-only, for the network layer. Its repo
# has no CMakeLists, so FetchContent only downloads it and the `asio`
# interface target below exposes the headers.
FetchContent_Declare(
    asio
    GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
    GIT_TAG        asio-1-30-2
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(asio)

# JSON, header-only, for the scene files (engine/src/scene). A release
# archive with its headers alone: the git repository is far heavier.
FetchContent_Declare(
    json
    URL      https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
)
FetchContent_MakeAvailable(json)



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
set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "RelWithDebInfo")

# AddressSanitizer flags for the engine and its tests, Debug only. Not on
# Windows: MinGW's GCC ships no ASan runtime.
if(WIN32)
    set(SOLYPENGINE_ASAN "")
else()
    set(SOLYPENGINE_ASAN $<$<CONFIG:Debug>:-fsanitize=address>)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# By default GCC marks the statics of templates "unique", and the system
# never unloads a library holding one: reloading the game or a plugin
# (Core::reload_game, Stop in the editor) ran its old code, whatever had
# been rebuilt since. engine/tests/reload_tests.cpp checks they do go.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND NOT WIN32)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-gnu-unique>)
endif()

# Header-only target for the Asio fetched above (needs a language enabled
# for Threads, hence after project()).
find_package(Threads REQUIRED)
add_library(asio INTERFACE)
target_include_directories(asio SYSTEM INTERFACE ${asio_SOURCE_DIR}/asio/include)
target_compile_definitions(asio INTERFACE ASIO_STANDALONE ASIO_NO_DEPRECATED)
target_link_libraries(asio INTERFACE Threads::Threads)
if(WIN32)
    target_link_libraries(asio INTERFACE ws2_32 mswsock)
endif()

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
# The terminal renderer (ncurses, no raylib): independent of the option
# above, so a build without raylib can still play in a terminal.
option(SOLYPENGINE_ASCII "Build the ASCII terminal renderer plugin" ON)
# The editor: its plugin (plugins/editor, F1), which needs the raylib
# renderer, and everything there is for it in the engine, the renderer and
# the games (SOLYPENGINE_EDITOR_TOOLS). Nothing of it is left in Release: a
# build to ship.
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(editor_default OFF)
else()
    set(editor_default ON)
endif()
option(SOLYPENGINE_EDITOR "Build the editor" ${editor_default})
if(SOLYPENGINE_EDITOR)
    add_compile_definitions(SOLYPENGINE_EDITOR_TOOLS)
endif()

# `./build.sh editor`: the engine opens in the editor instead of in the
# game, and everything made to be edited (scenes, shaders) is read from the
# source tree, as in Debug.
option(SOLYPENGINE_EDITOR_BUILD "Start in the editor" OFF)
if(SOLYPENGINE_EDITOR_BUILD AND NOT (SOLYPENGINE_GRAPHICS AND SOLYPENGINE_EDITOR))
    message(FATAL_ERROR "SOLYPENGINE_EDITOR_BUILD needs SOLYPENGINE_GRAPHICS and SOLYPENGINE_EDITOR")
endif()
set(SOLYPENGINE_READ_SOURCES $<OR:$<CONFIG:Debug>,$<BOOL:${SOLYPENGINE_EDITOR_BUILD}>>)

# Each of a game's systems a library of its own, replaced in the running game
# when it's rebuilt (cmake/SplitSystems.cmake). Not on Windows, where this
# was never tried.
if(SOLYPENGINE_EDITOR_BUILD AND NOT WIN32)
    set(split_default ON)
else()
    set(split_default OFF)
endif()
option(SOLYPENGINE_SPLIT_SYSTEMS "One library per system of the game" ${split_default})
if(SOLYPENGINE_SPLIT_SYSTEMS AND (WIN32 OR NOT SOLYPENGINE_EDITOR))
    message(FATAL_ERROR "SOLYPENGINE_SPLIT_SYSTEMS needs SOLYPENGINE_EDITOR, and isn't for Windows")
endif()
include(cmake/SplitSystems.cmake)
define_property(TARGET PROPERTY SYSTEM_LIBRARIES BRIEF_DOCS "The libraries of a game's systems"
    FULL_DOCS "Set by solypengine_split_systems")

# One executable with the game in it (cmake/Package.cmake), to hand out:
# what is a library elsewhere is linked into the engine.
option(SOLYPENGINE_PACKAGE "Build one executable holding the renderer, the game and its files" OFF)
if(SOLYPENGINE_PACKAGE AND (NOT SOLYPENGINE_GRAPHICS OR SOLYPENGINE_EDITOR OR SOLYPENGINE_ASCII))
    message(FATAL_ERROR "SOLYPENGINE_PACKAGE needs SOLYPENGINE_GRAPHICS, without SOLYPENGINE_EDITOR nor SOLYPENGINE_ASCII")
endif()
set(SOLYPENGINE_PACKAGE_GAME bullethell CACHE STRING "The game a package holds: the name of its directory")
if(SOLYPENGINE_PACKAGE)
    if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/${SOLYPENGINE_PACKAGE_GAME}/CMakeLists.txt)
        message(FATAL_ERROR "No game to package in ./${SOLYPENGINE_PACKAGE_GAME}")
    endif()
    set(SOLYPENGINE_LIBRARY_TYPE OBJECT)
else()
    set(SOLYPENGINE_LIBRARY_TYPE SHARED)
endif()
include(cmake/Package.cmake)

# solypengine_claim_output(<target>): for what is built into the source tree
# (the engine, games, plugins, renderers), the same files whatever the build
# directory. Switching from one build to another links them again.
function(solypengine_claim_output target)
    # A package leaves the source tree alone.
    if(SOLYPENGINE_PACKAGE)
        return()
    endif()
    add_custom_target(${target}_claim
        COMMAND ${CMAKE_COMMAND}
            "-DOUTPUT=$<TARGET_FILE_DIR:${target}>/$<TARGET_FILE_NAME:${target}>"
            "-DSTAMP=${CMAKE_SOURCE_DIR}/.built-by/${target}"
            "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
            -P ${CMAKE_SOURCE_DIR}/cmake/ClaimOutput.cmake
        VERBATIM)
    add_dependencies(${target} ${target}_claim)
endfunction()

# In Debug too, all is optimized a little, and what does the most arithmetic
# as in Release (ASan and the asserts stay): with -O0, glm alone made a game
# with a dozen skeletons run at 5 fps, and the rest took half of each frame.
# Turn it off to step through the code line by line.
option(SOLYPENGINE_FAST_DEBUG "Optimize Debug builds: -O1, the hottest files -O2" ON)
if(SOLYPENGINE_FAST_DEBUG)
    # Before the subdirectories; a file's own options, below, come after.
    add_compile_options($<$<CONFIG:Debug>:-O1>)
endif()
# solypengine_hot(<source>...): from the directory their target is made in.
function(solypengine_hot)
    if(SOLYPENGINE_FAST_DEBUG)
        set_source_files_properties(${ARGN} PROPERTIES COMPILE_OPTIONS "$<$<CONFIG:Debug>:-O2>"
            # Else the linker may keep the slow copy, made by another file.
            COMPILE_DEFINITIONS "$<$<CONFIG:Debug>:GLM_FORCE_INLINE>")
    endif()
endfunction()

# solypengine_components_in(<file> <source>...): the game's COMPONENTs are
# registered by that file alone, which includes all their headers, and not
# again by every source: more than half of their compile time otherwise
# (engine/includes/ecs/Declare.hpp).
function(solypengine_components_in file)
    set(others ${ARGN})
    list(REMOVE_ITEM others ${CMAKE_CURRENT_SOURCE_DIR}/${file})
    set_property(SOURCE ${others} APPEND PROPERTY COMPILE_DEFINITIONS SOLYPENGINE_COMPONENTS_ELSEWHERE)
endfunction()

# Before the games: defines solypengine_add_plugin, and games may link
# against plugins.
add_subdirectory(plugins)
if(SOLYPENGINE_PACKAGE)
    # One game only.
    add_subdirectory(${SOLYPENGINE_PACKAGE_GAME})
else()
    add_subdirectory(bullethell)
    add_subdirectory(crypt)
    # A game with a repository of its own, cloned here or not.
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tactical/CMakeLists.txt)
        add_subdirectory(tactical)
    endif()
endif()
add_subdirectory(engine)
if(SOLYPENGINE_GRAPHICS)
    add_subdirectory(graphics)
endif()
if(SOLYPENGINE_ASCII)
    add_subdirectory(ascii)
endif()

if(SOLYPENGINE_PACKAGE)
    # BULLETHELL_PLUGINS and the like, set by the game's CMakeLists.
    string(TOUPPER ${SOLYPENGINE_PACKAGE_GAME} game)
    solypengine_package(${SOLYPENGINE_PACKAGE_GAME} RENDERER graphics PLUGINS ${${game}_PLUGINS})
endif()
