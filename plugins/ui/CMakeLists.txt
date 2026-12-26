# Screens made of components (menus, HUD): boxes placed within one another,
# buttons, texts showing the game's values. The renderer only sees the usual
# 2D components, this plugin links against none.
solypengine_add_plugin(ui)
# At every frame, over every box.
solypengine_hot(src/Interface.cpp)

# Headless tests: no window, no plugin loading.
file(GLOB UI_TESTS_ENGINE_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/engine/src/ecs/*.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/ecs/ThreadPool/*.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/components/*.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/graphics/*.cpp)
add_executable(ui_tests
    tests/ui_tests.cpp src/Descriptions.cpp src/Input.cpp src/Interface.cpp src/Values.cpp
    ${CMAKE_SOURCE_DIR}/engine/src/systems/TransformSystem.cpp
    ${UI_TESTS_ENGINE_SOURCES})
target_include_directories(ui_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/includes
    ${CMAKE_SOURCE_DIR}/engine/includes)
target_link_libraries(ui_tests PRIVATE glm)
target_compile_features(ui_tests PRIVATE cxx_std_20)
target_compile_options(ui_tests PRIVATE ${SOLYPENGINE_ASAN})
target_link_options(ui_tests PRIVATE ${SOLYPENGINE_ASAN})
add_test(NAME ui COMMAND ui_tests)
