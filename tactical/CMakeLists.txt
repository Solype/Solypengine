# The tactical FPS. Same arrangement as bullethell/CMakeLists.txt, without
# scenes: its building is made from a seed.
file(GLOB TACTICAL_SOURCES CONFIGURE_DEPENDS src/*.cpp)
# One SYSTEM per file there (cmake/SplitSystems.cmake).
file(GLOB TACTICAL_SYSTEMS CONFIGURE_DEPENDS src/systems/*.cpp)

# Every block broken goes over the whole building.
solypengine_hot(src/Building.cpp src/Plan.cpp src/Decor.cpp)

solypengine_components_in(src/Components.cpp ${TACTICAL_SOURCES} ${TACTICAL_SYSTEMS})

add_library(tactical SHARED ${TACTICAL_SOURCES})
if(NOT SOLYPENGINE_SPLIT_SYSTEMS)
    target_sources(tactical PRIVATE ${TACTICAL_SYSTEMS})
endif()
target_include_directories(tactical PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/includes)
target_compile_features(tactical PUBLIC cxx_std_20)
set_target_properties(tactical PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/games
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/games
    BUILD_RPATH "$ORIGIN/../plugins")
solypengine_claim_output(tactical)

# Also in TacticalGame's GameInterface::plugins.
set(TACTICAL_PLUGINS physics network ui)
target_link_libraries(tactical PRIVATE game_headers glm ${TACTICAL_PLUGINS})

if(SOLYPENGINE_SPLIT_SYSTEMS)
    solypengine_split_systems(tactical
        SYSTEMS ${TACTICAL_SYSTEMS}
        LINK game_headers glm ${TACTICAL_PLUGINS}
        HEADERS
            ${CMAKE_CURRENT_SOURCE_DIR}/includes
            ${CMAKE_SOURCE_DIR}/engine/includes
            ${CMAKE_SOURCE_DIR}/plugins/physics/includes
            ${CMAKE_SOURCE_DIR}/plugins/network/includes
            ${CMAKE_SOURCE_DIR}/plugins/ui/includes)
endif()

# The sounds: sounds/make_sounds.py.
file(GLOB TACTICAL_SOUNDS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/sounds/*.wav)
# Those of Level.hpp and Arsenal.hpp only: models/CREDITS.md has them all.
foreach(model player punk hoodie worker pistol
        held_rifle held_smg held_shotgun held_sniper held_pistol held_smg_compact
        sight_dot sight_holo sight_combat sight_scope sight_scope_view
        arms_rifle arms_smg arms_shotgun arms_sniper arms_pistol arms_smg_compact)
    file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/models/${model}.glb DESTINATION ${CMAKE_SOURCE_DIR}/games/tactical)
endforeach()
file(COPY ${TACTICAL_SOUNDS} ${CMAKE_CURRENT_SOURCE_DIR}/fonts/LiberationSans-Bold.ttf
    ${CMAKE_CURRENT_SOURCE_DIR}/fonts/LiberationSans-LICENSE.txt DESTINATION ${CMAKE_SOURCE_DIR}/games/tactical)

# The building alone.
add_executable(building_tests tests/building_tests.cpp src/Building.cpp src/Plan.cpp src/Decor.cpp)
target_include_directories(building_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/includes)
target_link_libraries(building_tests PRIVATE glm)
target_compile_features(building_tests PRIVATE cxx_std_20)
target_compile_options(building_tests PRIVATE ${SOLYPENGINE_ASAN})
target_link_options(building_tests PRIVATE ${SOLYPENGINE_ASAN})
add_test(NAME building COMMAND building_tests)

# The game itself, as bullethell's game_tests.
if(NOT WIN32 AND SOLYPENGINE_GRAPHICS)
    add_executable(tactical_tests
        tests/tactical_tests.cpp
        src/Building.cpp
        src/Plan.cpp
        src/Decor.cpp
        src/Style.cpp
        ${CMAKE_SOURCE_DIR}/plugins/physics/src/physics/Narrowphase3D.cpp
        ${CMAKE_SOURCE_DIR}/plugins/physics/src/physics/PhysicsWorld3D.cpp
        ${CMAKE_SOURCE_DIR}/plugins/physics/src/physics/Mesh3D.cpp
        ${CMAKE_SOURCE_DIR}/plugins/ui/src/Values.cpp
        $<FILTER:$<TARGET_OBJECTS:engine>,EXCLUDE,main\\.cpp>)
    target_include_directories(tactical_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/includes
        ${CMAKE_SOURCE_DIR}/engine/includes
        ${CMAKE_SOURCE_DIR}/plugins/physics/includes
        ${CMAKE_SOURCE_DIR}/plugins/network/includes
        ${CMAKE_SOURCE_DIR}/plugins/ui/includes)
    target_link_libraries(tactical_tests PRIVATE glm nlohmann_json::nlohmann_json)
    target_compile_features(tactical_tests PRIVATE cxx_std_20)
    target_compile_options(tactical_tests PRIVATE ${SOLYPENGINE_ASAN})
    target_link_options(tactical_tests PRIVATE ${SOLYPENGINE_ASAN})
    set_target_properties(tactical_tests PROPERTIES ENABLE_EXPORTS ON)
    set(plugin_files)
    foreach(plugin ${TACTICAL_PLUGINS})
        list(APPEND plugin_files $<TARGET_FILE:${plugin}>)
    endforeach()
    add_dependencies(tactical_tests tactical ${TACTICAL_PLUGINS})
    # From the root: it reads ./games/tactical.
    # One each, to run at the same time.
    foreach(part start keys targets friends loadout walls windows enemies stealth moves stairs floors flow menu net host lag rewind)
        add_test(NAME tactical_${part}
            COMMAND tactical_tests ${part} $<TARGET_FILE:tactical> ${CMAKE_SOURCE_DIR}/games/tactical.systems ${plugin_files}
            WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    endforeach()
endif()
