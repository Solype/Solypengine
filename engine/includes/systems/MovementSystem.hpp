#pragma once

#include "ecs/BaseSystem.hpp"
#include "components/Transform.hpp"
#include "components/Velocity.hpp"
#include "quadtree/Quadtree.hpp"

// Integrates position from velocity for every entity carrying both a
// Transform and a Velocity: pos += velocity * dt, once, every frame. The
// engine's one place that turns "this entity moves at this rate" into an
// actual position change — game code sets Velocity and never hand-rolls
// its own pos += v * dt.
//
// Declares physics::Quadtree as a resource so it has access to the same
// broad-phase spatial index CollisionSystem maintains (see
// quadtree/Quadtree.hpp) — CollisionSystem runs later in the frame and
// rebuilds it from this frame's positions, so what's visible here is last
// frame's snapshot. Not read yet; this is groundwork for movement-time
// spatial queries (e.g. avoidance) without every such feature needing to
// build its own index.
class MovementSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, physics::Velocity>,
    ecs::Resources<physics::Quadtree>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
