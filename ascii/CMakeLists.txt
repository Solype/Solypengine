# The terminal renderer plugin: everything drawn as ASCII through ncurses,
# no raylib, no window, no GPU. Needs the wide-character ncurses (the
# HUD's text is UTF-8); skipped with a message when it isn't installed
# (Fedora: ncurses-devel, Debian/Ubuntu: libncurses-dev).
# Not on Windows yet: Terminal takes the tty over the POSIX way (dup of
# stdout, SIGINT, xterm mouse tracking), never tried on a Windows console.
if(WIN32)
    message(STATUS "Windows: the ASCII renderer is not built")
    return()
endif()
set(CURSES_NEED_WIDE TRUE)
find_package(Curses)
if(NOT CURSES_FOUND)
    message(STATUS "ncursesw not found: the ASCII renderer is not built")
    return()
endif()

# glTF loading (the game's models), header-only. Its repo has no
# CMakeLists, so FetchContent only downloads it.
FetchContent_Declare(
    cgltf
    GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
    GIT_TAG        v1.14
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(cgltf)

file(GLOB_RECURSE ASCII_SOURCES
    CONFIGURE_DEPENDS
    src/*.cpp
)

# dlopen'd by Core from ./renderers, like the raylib one.
add_library(ascii SHARED
    ${ASCII_SOURCES}
)

target_include_directories(ascii
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/includes
        ${CURSES_INCLUDE_DIRS}
)
target_include_directories(ascii SYSTEM PRIVATE ${cgltf_SOURCE_DIR})

target_compile_definitions(ascii PRIVATE NCURSES_WIDECHAR=1)
# Optimized even in Debug: at -O0, glm makes the per-cell ray casting
# about 100 ms/frame, unplayable. Still -g, and the engine keeps ASan.
target_compile_options(ascii PRIVATE ${CURSES_CFLAGS} $<$<CONFIG:Debug>:-O2 -g>)

target_link_libraries(ascii
    PRIVATE
        ${CURSES_LIBRARIES}
        glm
        game_headers
)

target_compile_features(ascii
    PUBLIC
        cxx_std_20
)

set_target_properties(ascii PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/renderers
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/renderers
)
