# The terminal renderer plugin: everything drawn as ASCII through ncurses,
# no raylib, no window, no GPU. Needs the wide-character ncurses (the
# HUD's text is UTF-8); skipped with a message when it isn't installed
# (Fedora: ncurses-devel, Debian/Ubuntu: libncurses-dev).
# Not on Windows, where Terminal drives the console directly.
if(NOT WIN32)
    set(CURSES_NEED_WIDE TRUE)
    find_package(Curses)
    if(NOT CURSES_FOUND)
        message(STATUS "ncursesw not found: the ASCII renderer is not built")
        return()
    endif()
endif()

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
solypengine_claim_output(ascii)
