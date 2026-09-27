#pragma once

#include "Enemy.hpp"
#include "ecs/BaseSystem.hpp"
#include "graphics/components3d.hpp"
#include "physics/LandedEvent.hpp"

// Activates an enemy the frame it first lands (Enemy::landed, which lets
// EnemyAISystem take over) and switches it from its falling clip to
// walking. Must run after PhysicsSystem3D (it reads that frame's
// LandedEvent).
class EnemyLandingSystem : public ecs::BaseSystem<
    ecs::Components<bullethell::Enemy, bullethell::Dying, components3d::SkeletalAnimation>,
    ecs::Resources<>,
    ecs::Events<physics::LandedEvent>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
