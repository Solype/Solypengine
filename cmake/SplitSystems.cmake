# solypengine_split_systems(<game> SYSTEMS <source>... LINK <library>... HEADERS <directory>...)
#
# The editor's build: each SYSTEM of SYSTEMS (one per file, of the same
# name) is a library of its own, ./games/<game>.systems/<name>.so. Rebuilt
# while the game runs, it replaces the running one (engine/includes/game/SystemLibraries.hpp).
#
# LINK: what they need, besides the game. HEADERS: where the headers they
# share with the game are. The game and its systems carry a fingerprint of
# them, for the engine not to put together what doesn't match.
function(solypengine_split_systems game)
    cmake_parse_arguments(ARG "" "" "SYSTEMS;LINK;HEADERS" ${ARGN})
    set(directory ${CMAKE_SOURCE_DIR}/games/${game}.systems)
    set(generated ${CMAKE_CURRENT_BINARY_DIR}/${game}_systems)
    file(MAKE_DIRECTORY ${directory} ${generated})

    set(names)
    foreach(source ${ARG_SYSTEMS})
        get_filename_component(name ${source} NAME_WE)
        list(APPEND names ${name})
    endforeach()

    # --- The fingerprint ---
    set(headers)
    foreach(include_dir ${ARG_HEADERS})
        file(GLOB_RECURSE found CONFIGURE_DEPENDS ${include_dir}/*.hpp ${include_dir}/*.tpp)
        list(APPEND headers ${found})
    endforeach()
    string(REPLACE ";" "\n" listed "${headers};${ARG_SYSTEMS}")
    file(CONFIGURE OUTPUT ${generated}/files.txt CONTENT "${listed}\n")
    string(REPLACE ";" "," own "${names}")
    add_custom_command(
        OUTPUT ${generated}/headers.checked
        BYPRODUCTS ${generated}/shared_headers.cpp
        COMMAND ${CMAKE_COMMAND}
            "-DFILES=${generated}/files.txt"
            "-DSYSTEMS=${own}"
            "-DOUTPUT=${generated}/shared_headers.cpp"
            -P ${CMAKE_SOURCE_DIR}/cmake/SharedHeaders.cmake
        COMMAND ${CMAKE_COMMAND} -E touch ${generated}/headers.checked
        DEPENDS ${headers} ${ARG_SYSTEMS} ${generated}/files.txt ${CMAKE_SOURCE_DIR}/cmake/SharedHeaders.cmake
        VERBATIM)
    add_custom_target(${game}_headers_checked DEPENDS ${generated}/headers.checked)
    add_library(${game}_shared_headers OBJECT ${generated}/shared_headers.cpp)
    add_dependencies(${game}_shared_headers ${game}_headers_checked)

    # --- The game, without them ---
    target_sources(${game} PRIVATE $<TARGET_OBJECTS:${game}_shared_headers>)
    string(REPLACE ";" "\;" all "${names}")
    target_compile_definitions(${game} PRIVATE "SOLYPENGINE_SYSTEMS_ELSEWHERE=\"\;${all}\;\"")

    # --- The systems ---
    set(published)
    foreach(source ${ARG_SYSTEMS})
        get_filename_component(name ${source} NAME_WE)
        set(target ${game}_${name})
        add_library(${target} MODULE ${source} $<TARGET_OBJECTS:${game}_shared_headers>)
        target_link_libraries(${target} PRIVATE ${game} ${ARG_LINK})
        set(others ${names})
        list(REMOVE_ITEM others ${name})
        string(REPLACE ";" "\;" others "${others}")
        target_compile_definitions(${target} PRIVATE "SOLYPENGINE_SYSTEMS_ELSEWHERE=\"\;${others}\;\"")
        set_target_properties(${target} PROPERTIES
            PREFIX ""
            OUTPUT_NAME ${name}
            LIBRARY_OUTPUT_DIRECTORY ${generated}
            BUILD_RPATH "$ORIGIN/..;$ORIGIN/../../plugins"
            # Not again because the code of the game itself changed.
            LINK_DEPENDS_NO_SHARED ON)

        # Moved into place complete: the engine may be looking.
        add_custom_command(
            OUTPUT ${directory}/${name}.so
            COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:${target}> ${directory}/${name}.so.new
            COMMAND ${CMAKE_COMMAND} -E touch ${directory}/${name}.so.new
            COMMAND ${CMAKE_COMMAND} -E rename ${directory}/${name}.so.new ${directory}/${name}.so
            DEPENDS ${target}
            VERBATIM)
        list(APPEND published ${directory}/${name}.so)
    endforeach()
    add_custom_target(${game}_systems ALL DEPENDS ${published})
    set_target_properties(${game} PROPERTIES SYSTEM_LIBRARIES "${published}")

    # Those of systems that are gone.
    file(GLOB present ${directory}/*.so)
    foreach(library ${present})
        if(NOT library IN_LIST published)
            file(REMOVE ${library})
        endif()
    endforeach()
endfunction()
