# Plugins: shared libraries the engine loads from ./plugins before the
# game (see engine/includes/game/PluginInterface.hpp). Each subdirectory
# with a CMakeLists.txt is one plugin, laid out like a game (src/,
# includes/), and declares itself with solypengine_add_plugin.
#
# The built libraries land right here, next to their sources: ./plugins is
# both the source folder and the runtime one (the .so/.dll are
# git-ignored).

set(SOLYPENGINE_PLUGIN_DIR ${CMAKE_CURRENT_SOURCE_DIR} CACHE INTERNAL "")

# solypengine_add_plugin(<name> [DEPENDS <plugin>...])
#
# Builds lib<name>.so (lib<name>.dll) from src/*.cpp, with includes/ as its
# public headers. DEPENDS links against other plugins, so this one can use
# their types and functions: their headers come along, and the engine finds
# them at load time ($ORIGIN RPATH, SetDllDirectory on Windows). That only
# links: list them in the plugin's PluginInterface::dependencies too, for
# on_init to follow the same order.
#
# A game uses a plugin the same way: target_link_libraries(<game> PRIVATE
# <plugin>), plus BUILD_RPATH "$ORIGIN/../plugins" on Linux, and the
# plugin's name in GameInterface::plugins.
function(solypengine_add_plugin name)
    cmake_parse_arguments(ARG "" "" "DEPENDS" ${ARGN})

    file(GLOB_RECURSE sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
    add_library(${name} ${SOLYPENGINE_LIBRARY_TYPE} ${sources})

    target_include_directories(${name} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/includes)
    target_compile_features(${name} PUBLIC cxx_std_20)
    target_link_libraries(${name}
        PUBLIC
            ${ARG_DEPENDS}
        PRIVATE
            game_headers
            glm
    )

    set_target_properties(${name} PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY ${SOLYPENGINE_PLUGIN_DIR}
        RUNTIME_OUTPUT_DIRECTORY ${SOLYPENGINE_PLUGIN_DIR}
        BUILD_RPATH "$ORIGIN"
    )
    solypengine_claim_output(${name})
endfunction()

file(GLOB plugin_dirs LIST_DIRECTORIES true ${CMAKE_CURRENT_SOURCE_DIR}/*)
foreach(dir ${plugin_dirs})
    if(IS_DIRECTORY ${dir} AND EXISTS ${dir}/CMakeLists.txt)
        add_subdirectory(${dir})
    endif()
endforeach()
