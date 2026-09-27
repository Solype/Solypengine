#pragma once

#include "ecs/BaseSystem.hpp"
#include "components/Collider3D.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "physics/Contact3DEvent.hpp"
#include "physics/LandedEvent.hpp"
#include "physics/PhysicsWorld3D.hpp"

// Runs the 3D physics (physics::PhysicsWorld3D, a registry resource) once
// per frame: every entity with a Transform and a physics::Collider3D
// becomes a body (dynamic/kinematic with a physics::RigidBody3D, static
// otherwise), the world steps by the frame's scaled dt, and moving bodies'
// positions, rotations, velocities and sleep/grounded state are written
// back. Nothing runs while dt is 0 (EngineState::time_scale 0: paused).
//
// Publishes a physics::Contact3DEvent per touching pair, and appends a
// physics::LandedEvent for each body that became grounded — the same
// event physics::Airborne landings use, so it runs after GravitySystem.
//
// The world resource stays locked for the whole step, so other systems'
// queries (raycast, overlap_sphere) always see one complete step.
class PhysicsSystem3D : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, physics::Collider3D, physics::RigidBody3D>,
    ecs::Resources<physics::PhysicsWorld3D>,
    ecs::Events<physics::Contact3DEvent, physics::LandedEvent>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
