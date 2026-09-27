#pragma once

#include "Enemy.hpp"
#include "ecs/BaseSystem.hpp"
#include "components/Velocity.hpp"
#include "graphics/components3d.hpp"

// Plays out a killed enemy (see Dying): the first frame it stops it and
// switches it to its death clip, then deletes it once Dying::remaining
// runs out. dt-driven, so it freezes along with everything else while the
// game is paused.
class EnemyDeathSystem : public ecs::BaseSystem<
    ecs::Components<bullethell::Dying, physics::Velocity, components3d::SkeletalAnimation>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
