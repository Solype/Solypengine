#pragma once

#include "ecs/BaseSystem.hpp"
#include "components/components2d.hpp"

// Advances every SpriteAnimation by dt and writes the frame it lands on
// into that same entity's SpriteFrame — the one place that turns "this
// entity plays this animation" into an actual source rectangle, the same
// way MovementSystem is the one place that turns Velocity into a
// position change.
class SpriteAnimationSystem : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<>, ecs::RWComp<components2d::SpriteAnimation, components2d::SpriteFrame>>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
