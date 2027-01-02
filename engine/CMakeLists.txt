file(GLOB_RECURSE ENGINE_SOURCES
CONFIGURE_DEPENDS
    src/*.cpp
)

add_executable(engine
    ${ENGINE_SOURCES}
)

solypengine_hot(src/animation/Pose.cpp src/animation/Model.cpp src/animation/Gltf.cpp src/systems/PoseSystem.cpp src/systems/TransformSystem.cpp
    src/components/Transform.cpp src/components/GlobalTransform.cpp)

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
target_compile_options(
  engine PRIVATE -g ${SOLYPENGINE_ASAN}
)
target_link_options(engine PRIVATE ${SOLYPENGINE_ASAN})
# Export the engine's own symbols so game/renderer plugins (bullethell,
# graphics, ascii) can resolve references to engine-side code (e.g.
# renderer::Color's static members): -rdynamic on Linux, where they are
# resolved at dlopen time. A Windows DLL must resolve them when it is
# linked instead, against the import library of solypengine.exe (see
# game_headers below).
if(NOT SOLYPENGINE_PACKAGE)
    set_target_properties(engine PROPERTIES ENABLE_EXPORTS ON)
endif()
if(WIN32 AND NOT SOLYPENGINE_PACKAGE)
  target_link_options(engine PRIVATE -Wl,--export-all-symbols)
endif()

# timeBeginPeriod, for a headless server's sleeps. A package has it from
# raylib: named here, it would come before raylib, and its PlaySound clash.
if(WIN32 AND NOT SOLYPENGINE_PACKAGE)
    target_link_libraries(engine PRIVATE winmm)
endif()

target_link_libraries(engine
    PUBLIC
        glm
    PRIVATE
        nlohmann_json::nlohmann_json
)

target_compile_features(engine
    PRIVATE
        cxx_std_20
)

set_target_properties(engine PROPERTIES
    OUTPUT_NAME solypengine
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}
)
solypengine_claim_output(engine)
if(SOLYPENGINE_EDITOR_BUILD)
    target_compile_definitions(engine PRIVATE SOLYPENGINE_EDITOR_BUILD)
endif()


add_library(game_headers INTERFACE)

target_include_directories(game_headers
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/includes
        ${CMAKE_CURRENT_SOURCE_DIR}/includes/game
        ${CMAKE_CURRENT_SOURCE_DIR}/includes/graphics
        ${CMAKE_CURRENT_SOURCE_DIR}/includes/ecs
)
if(WIN32 AND NOT SOLYPENGINE_PACKAGE)
  target_link_libraries(game_headers INTERFACE engine)
endif()


# The 3D physics tests (physics3d_tests) live with the physics plugin, in
# plugins/physics/CMakeLists.txt.

# Headless tests of the ECS core (registry lookups, entity ids, resources,
# events): no window, no plugin.
file(GLOB ECS_CORE_SOURCES CONFIGURE_DEPENDS src/ecs/*.cpp src/ecs/ThreadPool/*.cpp)
add_executable(ecs_tests
    tests/ecs_tests.cpp
    ${ECS_CORE_SOURCES}
    src/systems/TickBehaviorSystem.cpp
    src/components/GlobalTransform.cpp
    src/components/Transform.cpp
    src/systems/TransformSystem.cpp
    src/graphics/Color.cpp
)
target_include_directories(ecs_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/includes)
target_link_libraries(ecs_tests PRIVATE glm)
target_compile_features(ecs_tests PRIVATE cxx_std_20)
target_compile_options(ecs_tests PRIVATE ${SOLYPENGINE_ASAN})
target_link_options(ecs_tests PRIVATE ${SOLYPENGINE_ASAN})
# In every build, those without the editor included.
target_compile_definitions(ecs_tests PRIVATE SOLYPENGINE_EDITOR_TOOLS)
add_test(NAME ecs COMMAND ecs_tests)

# Headless tests of the renderers' shared parts (SceneOccluders, its grid
# and cache, the camera frustum): no window, no ECS registry.
add_executable(render_tests
    tests/render_tests.cpp
    src/components/GlobalTransform.cpp
    src/graphics/Color.cpp
)
target_include_directories(render_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/includes)
target_link_libraries(render_tests PRIVATE glm)
target_compile_features(render_tests PRIVATE cxx_std_20)
target_compile_options(render_tests PRIVATE ${SOLYPENGINE_ASAN})
target_link_options(render_tests PRIVATE ${SOLYPENGINE_ASAN})
add_test(NAME render COMMAND render_tests)

# Headless tests of what is heard: no sound card, a speaker that takes notes.
add_executable(audio_tests
    tests/audio_tests.cpp
    ${ECS_CORE_SOURCES}
    src/audio/Mixer.cpp
    src/audio/Dsp.cpp
    src/components/GlobalTransform.cpp
    src/graphics/Color.cpp
)
target_include_directories(audio_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/includes)
target_link_libraries(audio_tests PRIVATE glm)
target_compile_features(audio_tests PRIVATE cxx_std_20)
target_compile_options(audio_tests PRIVATE ${SOLYPENGINE_ASAN})
target_link_options(audio_tests PRIVATE ${SOLYPENGINE_ASAN})
add_test(NAME audio COMMAND audio_tests)

# Headless tests of models and skeletons, on the robot: no window, no GPU.
add_executable(animation_tests
    tests/animation_tests.cpp
    ${ECS_CORE_SOURCES}
    src/animation/Gltf.cpp
    src/animation/Model.cpp
    src/animation/Pose.cpp
    src/components/GlobalTransform.cpp
    src/components/Transform.cpp
    src/graphics/AssetStore.cpp
    src/graphics/Color.cpp
    src/graphics/EmbeddedFiles.cpp
    src/systems/PoseSystem.cpp
    src/systems/SkeletalAnimationSystem.cpp
    src/systems/TransformSystem.cpp
)
target_include_directories(animation_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/includes)
target_link_libraries(animation_tests PRIVATE glm nlohmann_json::nlohmann_json)
target_compile_features(animation_tests PRIVATE cxx_std_20)
target_compile_options(animation_tests PRIVATE ${SOLYPENGINE_ASAN})
target_link_options(animation_tests PRIVATE ${SOLYPENGINE_ASAN})
add_test(NAME animation COMMAND animation_tests ${CMAKE_SOURCE_DIR}/bullethell/Robot.glb)

# Loads, unloads and reloads real libraries: two generations of a tiny game
# made for it, then the plugins and the game, opened and closed only.
# dlopen: not on Windows. It needs them all built, into the source tree:
# not part of `./build.sh test`, which leaves what's there alone.
if(NOT WIN32 AND SOLYPENGINE_GRAPHICS AND NOT SOLYPENGINE_PACKAGE)
    foreach(generation 1 2)
        add_library(reload_fixture_${generation} MODULE tests/reload_fixture.cpp)
        target_compile_definitions(reload_fixture_${generation} PRIVATE GENERATION=${generation})
        target_link_libraries(reload_fixture_${generation} PRIVATE game_headers glm)
        target_compile_features(reload_fixture_${generation} PRIVATE cxx_std_20)
    endforeach()

    # The whole engine but its main: what the libraries expect to find.
    add_executable(reload_tests
        tests/reload_tests.cpp
        $<FILTER:$<TARGET_OBJECTS:engine>,EXCLUDE,main\\.cpp>)
    target_include_directories(reload_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/includes)
    target_link_libraries(reload_tests PRIVATE glm)
    target_compile_options(reload_tests PRIVATE ${SOLYPENGINE_ASAN})
    target_link_options(reload_tests PRIVATE ${SOLYPENGINE_ASAN})
    set_target_properties(reload_tests PROPERTIES ENABLE_EXPORTS ON)

    set(reloaded_libraries)
    foreach(library stats stats_report physics network scenes ui editor bullethell)
        if(TARGET ${library})
            list(APPEND reloaded_libraries $<TARGET_FILE:${library}>)
            add_dependencies(reload_tests ${library})
        endif()
    endforeach()
    add_test(NAME reload
        COMMAND reload_tests $<TARGET_FILE:reload_fixture_1> $<TARGET_FILE:reload_fixture_2> ${reloaded_libraries}
        WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

    # The same for a game's systems, each a library: a tiny game and the
    # versions of its systems, then the real ones if they are split.
    if(SOLYPENGINE_EDITOR)
        function(split_fixture name part version)
            add_library(split_${name} SHARED tests/split_fixture.cpp)
            target_compile_definitions(split_${name} PRIVATE PART=${part} VERSION=${version})
            target_link_libraries(split_${name} PRIVATE game_headers glm)
        endfunction()
        split_fixture(game 0 1)
        split_fixture(report_1 2 1)
        target_link_libraries(split_report_1 PRIVATE split_game)
        foreach(version 1 2 3 4 5)
            split_fixture(count_${version} 1 ${version})
            target_link_libraries(split_count_${version} PRIVATE split_game)
        endforeach()

        add_executable(split_systems_tests
            tests/split_systems_tests.cpp
            $<FILTER:$<TARGET_OBJECTS:engine>,EXCLUDE,main\\.cpp>)
        target_include_directories(split_systems_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/includes)
        target_link_libraries(split_systems_tests PRIVATE glm)
        target_compile_options(split_systems_tests PRIVATE ${SOLYPENGINE_ASAN})
        target_link_options(split_systems_tests PRIVATE ${SOLYPENGINE_ASAN})
        set_target_properties(split_systems_tests PROPERTIES ENABLE_EXPORTS ON)
        set(system_libraries)
        if(SOLYPENGINE_SPLIT_SYSTEMS)
            get_target_property(system_libraries bullethell SYSTEM_LIBRARIES)
        endif()
        add_test(NAME split_systems
            COMMAND split_systems_tests ${CMAKE_CURRENT_BINARY_DIR} ${system_libraries}
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    endif()
endif()
