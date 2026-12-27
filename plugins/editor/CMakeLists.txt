# The in-game editor (F1): entity list, inspector, pause and step, drawn
# with Dear ImGui through renderer::UiOverlay, so it links against neither
# the renderer nor raylib. Skipped without the graphics library: nothing
# else can draw it.
if(NOT SOLYPENGINE_GRAPHICS OR NOT SOLYPENGINE_EDITOR)
    # Nor kept from another build: the engine loads every plugin it finds.
    add_custom_target(no_editor ALL COMMAND ${CMAKE_COMMAND} -E rm -f
        ${SOLYPENGINE_PLUGIN_DIR}/${CMAKE_SHARED_LIBRARY_PREFIX}editor${CMAKE_SHARED_LIBRARY_SUFFIX}
        ${CMAKE_SOURCE_DIR}/.built-by/editor)
    return()
endif()

# Its repo has no CMakeLists: only downloaded, built into the plugin below.
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.9b-docking
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(imgui)

# The handles to move, turn and scale with: no CMakeLists either. Pinned to
# a commit of the same time as the ImGui above.
FetchContent_Declare(
    imguizmo
    GIT_REPOSITORY https://github.com/CedricGuillemet/ImGuizmo.git
    GIT_TAG        2310acda820d7383d4c4884b7945ada92cd16a47
)
FetchContent_MakeAvailable(imguizmo)

solypengine_add_plugin(editor DEPENDS scenes)

set(IMGUI_SOURCES
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
    ${imguizmo_SOURCE_DIR}/ImGuizmo.cpp
)
# Third-party code: its warnings aren't ours to fix.
set_source_files_properties(${IMGUI_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")
target_sources(editor PRIVATE ${IMGUI_SOURCES})
set(IMGUI_INCLUDES ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/misc/cpp ${imguizmo_SOURCE_DIR})
target_include_directories(editor SYSTEM PRIVATE ${IMGUI_INCLUDES})
# 32-bit indices, as renderer::UiOverlay takes them.
target_compile_definitions(editor PRIVATE "ImDrawIdx=unsigned int")

# Headless tests: the whole editor driven through renderer::UiOverlay,
# clicks and drags included, on a small world. No window, no renderer, no
# game started. Not part of `./build.sh test`, which has no graphics: run
# `ctest` in build/ or build-release/.
file(GLOB EDITOR_TESTS_ENGINE_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/engine/src/ecs/*.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/ecs/ThreadPool/*.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/components/*.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/scene/*.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/graphics/*.cpp)
add_executable(editor_tests
    tests/editor_tests.cpp
    src/EditorSystem.cpp
    src/EntityList.cpp
    src/EntityField.cpp
    src/ImGuiBridge.cpp
    src/Inspector.cpp
    src/Viewport.cpp
    ${IMGUI_SOURCES}
    ${EDITOR_TESTS_ENGINE_SOURCES}
    ${CMAKE_SOURCE_DIR}/engine/src/systems/TransformSystem.cpp
    ${CMAKE_SOURCE_DIR}/plugins/physics/src/Descriptions.cpp
    ${CMAKE_SOURCE_DIR}/plugins/scenes/src/Scenes.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ui/src/Descriptions.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ui/src/Input.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ui/src/Interface.cpp
    ${CMAKE_SOURCE_DIR}/plugins/ui/src/Values.cpp
    ${CMAKE_SOURCE_DIR}/plugins/physics/src/components/Velocity.cpp
)
target_include_directories(editor_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/includes
    ${CMAKE_SOURCE_DIR}/engine/includes
    ${CMAKE_SOURCE_DIR}/plugins/physics/includes
    ${CMAKE_SOURCE_DIR}/plugins/scenes/includes
    ${CMAKE_SOURCE_DIR}/plugins/ui/includes)
target_include_directories(editor_tests SYSTEM PRIVATE ${IMGUI_INCLUDES})
target_compile_definitions(editor_tests PRIVATE "ImDrawIdx=unsigned int")
target_link_libraries(editor_tests PRIVATE glm nlohmann_json::nlohmann_json)
target_compile_features(editor_tests PRIVATE cxx_std_20)
target_compile_options(editor_tests PRIVATE ${SOLYPENGINE_ASAN})
target_link_options(editor_tests PRIVATE ${SOLYPENGINE_ASAN})
add_test(NAME editor COMMAND editor_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
