#pragma once

#include "ecs/BaseSystem.hpp"
#include "components/Collider2D.hpp"
#include "components/Transform.hpp"
#include "components/Velocity.hpp"
#include "quadtree/Quadtree.hpp"

// Integrates position from velocity for every entity carrying both a
// Transform and a Velocity: pos += velocity * dt, once, every frame. The
// engine's one place that turns "this entity moves at this rate" into an
// actual position change — game code sets Velocity and never hand-rolls
// its own pos += v * dt.
//
// Also the one place that rebuilds the shared physics::Quadtree
// broad-phase index every frame (reset() then insert() for every
// Collider2D, moving or not) — this system already computes each mover's
// fresh position, and Transform (not GlobalTransform, which
// TransformSystem hasn't recomputed yet at this point in the frame) is
// exactly what the tree needs, so building it here means CollisionSystem
// (which runs later, after TransformSystem) can just read it instead of
// rebuilding its own.
class MovementSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, physics::Velocity, physics::Collider2D>,
    ecs::Resources<physics::Quadtree>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
