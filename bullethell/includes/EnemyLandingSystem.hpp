#pragma once

#include "Enemy.hpp"
#include "ecs/Declare.hpp"
#include "graphics/components3d.hpp"
#include "physics/LandedEvent.hpp"

// Activates an enemy the frame it first lands (Enemy::landed, which lets
// EnemyAISystem take over) and switches it from its falling clip to
// walking. Must run after PhysicsSystem3D (it reads that frame's
// LandedEvent).
SYSTEM(EnemyLandingSystem,
    ecs::Components<ecs::RdComp<bullethell::Dying>, ecs::RWComp<bullethell::Enemy, components3d::SkeletalAnimation>>,
    ecs::Resources<>,
    ecs::Events<physics::LandedEvent>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
