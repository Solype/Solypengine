#pragma once

#include "ecs/BaseSystem.hpp"
#include "components/Transform.hpp"
#include "components/Velocity.hpp"

// Integrates position from velocity for every entity carrying both a
// Transform and a Velocity: pos += velocity * dt, once, every frame. The
// engine's one place that turns "this entity moves at this rate" into an
// actual position change — game code sets Velocity and never hand-rolls
// its own pos += v * dt.
class MovementSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, physics::Velocity>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
