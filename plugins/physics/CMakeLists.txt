# The engine's physics as a plugin: 2D (legacy: Collider2D, Velocity,
# gravity, SpatialGrid broadphase) and 3D (PhysicsWorld3D, Collider3D,
# RigidBody3D). Games link against it to use its components (see
# bullethell/CMakeLists.txt).
solypengine_add_plugin(physics)
solypengine_hot(src/physics/PhysicsWorld3D.cpp src/physics/Narrowphase3D.cpp src/systems/PhysicsSystem3D.cpp)

# Headless tests of the 3D physics core (no window, no ECS, no plugin
# loading): `ctest --test-dir build` (or build-release), or run the binary
# directly.
add_executable(physics3d_tests
    tests/physics3d_tests.cpp
    src/physics/PhysicsWorld3D.cpp
    src/physics/Mesh3D.cpp
    src/physics/Narrowphase3D.cpp
)
target_include_directories(physics3d_tests
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/includes
        ${CMAKE_SOURCE_DIR}/engine/includes
)
target_link_libraries(physics3d_tests PRIVATE glm)
target_compile_features(physics3d_tests PRIVATE cxx_std_20)
target_compile_options(physics3d_tests PRIVATE ${SOLYPENGINE_ASAN})
target_link_options(physics3d_tests PRIVATE ${SOLYPENGINE_ASAN})
add_test(NAME physics3d COMMAND physics3d_tests)
