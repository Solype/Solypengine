#pragma once

#include "animation/Pose.hpp"
#include "ecs/BaseSystem.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include "components/GlobalTransform.hpp"
#include "components/Transform.hpp"
#include "physics/Contact3DEvent.hpp"
#include "physics/LandedEvent.hpp"
#include "physics/PhysicsWorld3D.hpp"
#include <cstdint>
#include <optional>
#include <vector>

// Runs the 3D physics (physics::PhysicsWorld3D, a registry resource) once
// per frame: every entity with a Transform and a physics::Collider3D
// has a body (dynamic/kinematic with a physics::RigidBody3D, static
// otherwise), the world steps by the frame's scaled dt, and moving bodies'
// positions, rotations, velocities and sleep/grounded state are written
// back. Nothing runs while dt is 0 (EngineState::time_scale 0: paused).
//
// Bodies live from one frame to the next: each frame refreshes them in
// place from the components (so game code can still set a velocity or
// teleport a Transform), adds one for each new Collider3D entity, and
// removes the ones whose entity or Collider3D is gone.
//
// Attached to a parent (GlobalTransform::_parent), a body is simulated
// where it is in the world, the parents' scale aside:
// - without a RigidBody3D, or kinematic, it follows its parent. Under a
//   dynamic body, it's a solid part of it for everything else, but doesn't
//   weigh on it nor stop it. Attached to a bone (components3d::AttachToBone)
//   it follows the bone: a hitbox;
// - dynamic, it goes its own way, whatever its parent does.
//
// Publishes a physics::Contact3DEvent per touching pair, and appends a
// physics::LandedEvent for each body that became grounded — the same
// event physics::Airborne landings use, so it runs after GravitySystem.
//
// The world resource stays locked for the whole step, so other systems'
// queries (raycast, overlap_sphere) always see one complete step.
class PhysicsSystem3D : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<ecs::GlobalTransform, physics::Collider3D, components3d::AttachToBone>, ecs::RWComp<ecs::Transform, physics::RigidBody3D>>,
    ecs::Resources<physics::PhysicsWorld3D>,
    ecs::Events<physics::Contact3DEvent, physics::LandedEvent>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    static constexpr std::uint32_t kNoBody = 0xFFFFFFFFu;

    // This frame's components behind world.bodies[i] (same index). Only
    // valid during execute(): sparse arrays may reallocate between frames.
    struct Link {
        ecs::Transform *transform = nullptr;
        physics::Collider3D const *collider = nullptr;
        physics::RigidBody3D *rigid_body = nullptr;
        std::uint32_t attachment = kNoBody; // in _attachments
    };

    // What a body under a parent was refreshed from.
    struct Attachment {
        glm::mat4 parent{1.0f}; // to world space
        int depth = 0;          // how many parents
        std::optional<ecs::entity> carrier; // the nearest one that is a dynamic body
        glm::vec3 position{0.0f};
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    };
    // Empty without a parent (one with a Transform).
    static std::optional<Attachment> attachment_of(ecs::entity entity, Accessor &sys_con);
    // Copies what the step did to `body` back into its components.
    void write_back(physics::Body3D const& body, Link const& link, Accessor &sys_con);

    // Entity index -> its body's index in world.bodies, or kNoBody.
    std::vector<std::uint32_t> _body_of;
    std::vector<Link> _links;
    std::vector<Attachment> _attachments;
    std::vector<std::uint32_t> _attached; // dynamic or kinematic bodies with a parent
};
