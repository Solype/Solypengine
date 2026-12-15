# The in-game editor (F1): entity list, inspector, pause and step, drawn
# with Dear ImGui through renderer::UiOverlay, so it links against neither
# the renderer nor raylib. Skipped without the graphics library: nothing
# else can draw it.
if(NOT SOLYPENGINE_GRAPHICS OR NOT SOLYPENGINE_EDITOR)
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

solypengine_add_plugin(editor)

set(IMGUI_SOURCES
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
)
# Third-party code: its warnings aren't ours to fix.
set_source_files_properties(${IMGUI_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")
target_sources(editor PRIVATE ${IMGUI_SOURCES})
target_include_directories(editor SYSTEM PRIVATE ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/misc/cpp)
# 32-bit indices, as renderer::UiOverlay takes them.
target_compile_definitions(editor PRIVATE "ImDrawIdx=unsigned int")
