#include "components/Airborne.hpp"
#include "components/Collider2D.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Velocity.hpp"
#include "game/PluginInterface.hpp"
#include "physics/CollisionEvent.hpp"
#include "physics/CollisionStats.hpp"
#include "physics/Contact3DEvent.hpp"
#include "physics/Descriptions.hpp"
#include "physics/LandedEvent.hpp"
#include "physics/PhysicsWorld3D.hpp"
#include "spatialgrid/SpatialGrid.hpp"
#include "systems/CollisionSystem.hpp"
#include "systems/GravitySystem.hpp"
#include "systems/MovementSystem.hpp"
#include "systems/PhysicsSystem3D.hpp"
#include "systems/PoseSystem.hpp"
#include "systems/TransformSystem.hpp"
#include <cstdio>
#include <memory>

namespace {

// The engine's physics, 2D (legacy) and 3D: its components, resources,
// events and systems, registered the way Core used to.
struct PhysicsPlugin : PluginInterface {
    void on_init(ecs::registry& reg) override
    {
        reg.register_component<physics::Collider2D>();
        reg.register_component<physics::Velocity>();
        reg.register_component<physics::RigidBody>();
        reg.register_component<physics::Airborne>();
        reg.register_component<physics::Collider3D>();
        reg.register_component<physics::RigidBody3D>();
        physics::describe_components(reg);

        // Shared broad-phase spatial index: MovementSystem rebuilds it every
        // frame, CollisionSystem (and anything else that declares it) can
        // read the same one instead of computing its own. See
        // spatialgrid/SpatialGrid.hpp.
        reg.emplace_resource<physics::SpatialGrid>();
        reg.emplace_resource<physics::CollisionStats>();
        // The 3D physics world (settings, stats, raycast/overlap queries),
        // stepped by PhysicsSystem3D.
        reg.emplace_resource<physics::PhysicsWorld3D>();

        reg.register_event<physics::CollisionEvent>();
        reg.register_event<physics::LandedEvent>();
        reg.register_event<physics::Contact3DEvent>();

        // TransformSystem is the engine's own (Core registers it before
        // loading plugins).
        auto transform_id = reg.systems().find_system<TransformSystem>();
        if (!transform_id)
            fprintf(stderr, "physics: no TransformSystem, systems left unordered\n");

        // Explicit dependency, same reasoning as collision_id below:
        // component-conflict layering alone doesn't guarantee
        // TransformSystem runs after MovementSystem within the same
        // layer-selection pass, and it needs this frame's up-to-date
        // Transform (moved by velocity), not last frame's.
        auto movement_id = reg.systems().add_system(std::make_unique<MovementSystem>());
        if (transform_id)
            transform_id->depends_on(movement_id);

        // Explicit dependency: component-conflict layering alone doesn't
        // guarantee CollisionSystem runs after TransformSystem within the
        // same layer-selection pass, and it needs this frame's up-to-date
        // GlobalTransform, not last frame's.
        auto collision_id = reg.systems().add_system(std::make_unique<CollisionSystem>());
        if (transform_id)
            collision_id.depends_on(*transform_id);

        // Before TransformSystem, same reason as MovementSystem: it changes
        // Transform (altitude), and this frame's GlobalTransform should
        // reflect it.
        auto gravity_id = reg.systems().add_system(std::make_unique<GravitySystem>());
        if (transform_id)
            transform_id->depends_on(gravity_id);

        // Same as gravity (moves Transform, so before TransformSystem), and
        // after GravitySystem: that one replace()s this frame's LandedEvent
        // queue, this one appends to it.
        auto physics3d_id = reg.systems().add_system(std::make_unique<PhysicsSystem3D>());
        physics3d_id.depends_on(gravity_id);
        // Places what is on a bone: colliders are there this tick.
        if (auto const pose_id = reg.systems().find_system<PoseSystem>())
            physics3d_id.depends_on(*pose_id);
        if (transform_id)
            transform_id->depends_on(physics3d_id);
    }
};

}

extern "C"
std::unique_ptr<PluginInterface> starter()
{
    return std::make_unique<PhysicsPlugin>();
}
