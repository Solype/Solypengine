# A game's scenes, one JSON file each, and going from one to another, behind
# the scenes::Scenes resource. The editor opens and saves them through it.
solypengine_add_plugin(scenes)

# Headless tests, on files of their own: no window, no plugin loading.
file(GLOB SCENES_TESTS_ENGINE_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/engine/src/ecs/*.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/ecs/ThreadPool/*.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/components/*.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/scene/*.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/graphics/*.cpp)
add_executable(scenes_tests tests/scenes_tests.cpp src/Scenes.cpp ${SCENES_TESTS_ENGINE_SOURCES})
target_include_directories(scenes_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/includes
    ${CMAKE_SOURCE_DIR}/engine/includes)
target_link_libraries(scenes_tests PRIVATE glm nlohmann_json::nlohmann_json)
target_compile_features(scenes_tests PRIVATE cxx_std_20)
target_compile_options(scenes_tests PRIVATE ${SOLYPENGINE_ASAN})
target_link_options(scenes_tests PRIVATE ${SOLYPENGINE_ASAN})
# What the editor does with them is tested in every build.
target_compile_definitions(scenes_tests PRIVATE SOLYPENGINE_EDITOR_TOOLS)
add_test(NAME scenes COMMAND scenes_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
