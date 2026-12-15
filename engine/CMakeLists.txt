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
set_target_properties(engine PROPERTIES ENABLE_EXPORTS ON)
if(WIN32)
  target_link_options(engine PRIVATE -Wl,--export-all-symbols)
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
if(WIN32)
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
    src/components/GlobalTransform.cpp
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
