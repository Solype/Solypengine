file(GLOB_RECURSE BULLETHELL_SOURCES
    CONFIGURE_DEPENDS
    src/*.cpp
)
# One SYSTEM per file there: in the editor's build each one is a library of
# its own (below), in the others they are part of the game's.
file(GLOB BULLETHELL_SYSTEMS CONFIGURE_DEPENDS src/systems/*.cpp)
if(SOLYPENGINE_SPLIT_SYSTEMS)
    list(REMOVE_ITEM BULLETHELL_SOURCES ${BULLETHELL_SYSTEMS})
endif()

solypengine_components_in(src/Components.cpp ${BULLETHELL_SOURCES} ${BULLETHELL_SYSTEMS})

add_library(bullethell ${SOLYPENGINE_LIBRARY_TYPE}
    ${BULLETHELL_SOURCES}
)

target_include_directories(bullethell
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/includes
)

target_compile_features(bullethell
    PUBLIC
        cxx_std_20
)

set_target_properties(bullethell PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/games
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/games
    # Finds the plugins it links against in ./plugins at load time (Linux;
    # on Windows the engine adds ./plugins to the DLL search path).
    BUILD_RPATH "$ORIGIN/../plugins"
)
solypengine_claim_output(bullethell)

# Plugins (plugins/) the game uses: linking gives it their headers
# (components, systems, resources) and code. Also listed in
# BulletHellGame's GameInterface::plugins, so the engine refuses to start
# the game without them. A package has them in it.
set(BULLETHELL_PLUGINS physics network scenes ui)
set(BULLETHELL_PLUGINS ${BULLETHELL_PLUGINS} PARENT_SCOPE)
target_link_libraries(bullethell
    PRIVATE
        game_headers
        glm
        ${BULLETHELL_PLUGINS}
)

if(SOLYPENGINE_SPLIT_SYSTEMS)
    solypengine_split_systems(bullethell
        SYSTEMS ${BULLETHELL_SYSTEMS}
        LINK game_headers glm ${BULLETHELL_PLUGINS}
        HEADERS
            ${CMAKE_CURRENT_SOURCE_DIR}/includes
            ${CMAKE_SOURCE_DIR}/engine/includes
            ${CMAKE_SOURCE_DIR}/plugins/physics/includes
            ${CMAKE_SOURCE_DIR}/plugins/network/includes
            ${CMAKE_SOURCE_DIR}/plugins/scenes/includes
            ${CMAKE_SOURCE_DIR}/plugins/ui/includes
    )
endif()

# Ship assets alongside the game's own .so, not the source tree — a real
# deployment only has ./games, not bullethell/.
# Robot.glb: raylib's example robot (examples/models/resources, CC0).
set(BULLETHELL_ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/Robot.glb)
if(SOLYPENGINE_PACKAGE)
    solypengine_embed_files(bullethell ./games ${BULLETHELL_ASSETS})
else()
    file(COPY ${BULLETHELL_ASSETS} DESTINATION ${CMAKE_SOURCE_DIR}/games)
endif()

# Game shaders: shipped in ./games/shaders; Debug and editor builds point the game at
# the source files instead, so the renderer's hot reload picks up edits
# made here (same arrangement as the engine's graphics/shaders).
set(BULLETHELL_SHADERS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/dissolve.fs)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${BULLETHELL_SHADERS})
if(SOLYPENGINE_PACKAGE)
    solypengine_embed_files(bullethell ./games/shaders ${BULLETHELL_SHADERS})
else()
    file(COPY ${BULLETHELL_SHADERS} DESTINATION ${CMAKE_SOURCE_DIR}/games/shaders)
endif()
target_compile_definitions(bullethell PRIVATE
    BULLETHELL_SHADER_DIR="$<IF:${SOLYPENGINE_READ_SOURCES},${CMAKE_CURRENT_SOURCE_DIR}/shaders,./games/shaders>"
)

# --- Scenes ---
# scenes/*.json, edited in the game's editor: one file per scene, named after
# it. Shipped in ./games/scenes; builds with the editor read and save the
# source files themselves.
file(GLOB BULLETHELL_SCENES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/scenes/*.json)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${BULLETHELL_SCENES})
if(SOLYPENGINE_PACKAGE)
    solypengine_embed_files(bullethell ./games/scenes ${BULLETHELL_SCENES})
else()
    file(COPY ${BULLETHELL_SCENES} DESTINATION ${CMAKE_SOURCE_DIR}/games/scenes)
endif()
if(SOLYPENGINE_GRAPHICS AND SOLYPENGINE_EDITOR)
    set(BULLETHELL_SCENE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/scenes)
else()
    set(BULLETHELL_SCENE_DIR ./games/scenes)
endif()
target_compile_definitions(bullethell PRIVATE BULLETHELL_SCENE_DIR="${BULLETHELL_SCENE_DIR}")

# Headless tests of the scene files (ecs::Scene), on the real ones with
# the real components: no window, no plugin, no game started.
file(GLOB SCENE_TESTS_ECS_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/engine/src/ecs/*.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/ecs/ThreadPool/*.cpp)
add_executable(scene_tests
    tests/scene_tests.cpp
    ${SCENE_TESTS_ECS_SOURCES}
    ${CMAKE_SOURCE_DIR}/engine/src/scene/Scene.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/components/GlobalTransform.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/components/Hierarchy.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/components/NativeDescriptions.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/components/Transform.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/graphics/AssetStore.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/graphics/Color.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/graphics/EmbeddedFiles.cpp
    ${CMAKE_SOURCE_DIR}/plugins/physics/src/Descriptions.cpp
    ${CMAKE_SOURCE_DIR}/plugins/physics/src/components/Velocity.cpp
    ${CMAKE_SOURCE_DIR}/plugins/physics/src/physics/Narrowphase3D.cpp
    ${CMAKE_SOURCE_DIR}/plugins/physics/src/physics/PhysicsWorld3D.cpp
    ${CMAKE_SOURCE_DIR}/plugins/physics/src/physics/Mesh3D.cpp
    ${CMAKE_SOURCE_DIR}/plugins/physics/src/systems/PhysicsSystem3D.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ui/src/Descriptions.cpp
)
target_include_directories(scene_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/includes
    ${CMAKE_SOURCE_DIR}/engine/includes
    ${CMAKE_SOURCE_DIR}/plugins/physics/includes
    ${CMAKE_SOURCE_DIR}/plugins/network/includes
    ${CMAKE_SOURCE_DIR}/plugins/ui/includes)
target_link_libraries(scene_tests PRIVATE glm nlohmann_json::nlohmann_json)
target_compile_features(scene_tests PRIVATE cxx_std_20)
target_compile_options(scene_tests PRIVATE ${SOLYPENGINE_ASAN})
target_link_options(scene_tests PRIVATE ${SOLYPENGINE_ASAN})
# Editing is tested in every build, those without the editor included.
target_compile_definitions(scene_tests PRIVATE SCENE_DIRECTORY="${CMAKE_CURRENT_SOURCE_DIR}/scenes" SOLYPENGINE_EDITOR_TOOLS)
add_test(NAME scene COMMAND scene_tests)

# The dungeon generator alone.
add_executable(dungeon_tests tests/dungeon_tests.cpp src/Dungeon.cpp ${CMAKE_SOURCE_DIR}/engine/src/graphics/Color.cpp)
target_include_directories(dungeon_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/includes ${CMAKE_SOURCE_DIR}/engine/includes)
target_link_libraries(dungeon_tests PRIVATE glm)
target_compile_features(dungeon_tests PRIVATE cxx_std_20)
target_compile_options(dungeon_tests PRIVATE ${SOLYPENGINE_ASAN})
target_link_options(dungeon_tests PRIVATE ${SOLYPENGINE_ASAN})
add_test(NAME dungeon COMMAND dungeon_tests)

# The game itself, its real libraries opened as the engine does, through its
# scenes. Like reload_tests: not on Windows, nor part of `./build.sh test`.
if(NOT WIN32 AND SOLYPENGINE_GRAPHICS AND NOT SOLYPENGINE_PACKAGE)
    add_executable(game_tests
        tests/game_tests.cpp
        ${CMAKE_SOURCE_DIR}/plugins/scenes/src/Scenes.cpp
        ${CMAKE_SOURCE_DIR}/plugins/ui/src/Input.cpp
        ${CMAKE_SOURCE_DIR}/plugins/ui/src/Interface.cpp
        ${CMAKE_SOURCE_DIR}/plugins/ui/src/Values.cpp
        $<FILTER:$<TARGET_OBJECTS:engine>,EXCLUDE,main\\.cpp>)
    target_include_directories(game_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/includes
        ${CMAKE_SOURCE_DIR}/engine/includes
        ${CMAKE_SOURCE_DIR}/plugins/physics/includes
        ${CMAKE_SOURCE_DIR}/plugins/network/includes
        ${CMAKE_SOURCE_DIR}/plugins/scenes/includes
        ${CMAKE_SOURCE_DIR}/plugins/ui/includes)
    target_link_libraries(game_tests PRIVATE glm nlohmann_json::nlohmann_json)
    target_compile_features(game_tests PRIVATE cxx_std_20)
    target_compile_options(game_tests PRIVATE ${SOLYPENGINE_ASAN})
    target_link_options(game_tests PRIVATE ${SOLYPENGINE_ASAN})
    set_target_properties(game_tests PROPERTIES ENABLE_EXPORTS ON)
    set(game_plugins)
    foreach(plugin ${BULLETHELL_PLUGINS})
        list(APPEND game_plugins $<TARGET_FILE:${plugin}>)
    endforeach()
    add_dependencies(game_tests bullethell ${BULLETHELL_PLUGINS})
    # From the root: it looks for ./games/scenes.
    add_test(NAME game
        COMMAND game_tests $<TARGET_FILE:bullethell> ${CMAKE_SOURCE_DIR}/games/bullethell.systems ${game_plugins}
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()
