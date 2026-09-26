#pragma once

#include "Enemy.hpp"
#include "ecs/BaseSystem.hpp"
#include "components/Collider2D.hpp"
#include "components/RigidBody.hpp"
#include "physics/LandedEvent.hpp"

// Activates an enemy the frame it touches the ground: gives it the
// Collider2D/RigidBody EnemySpawnSystem left off while it was falling.
// Must run after GravitySystem (it reads that frame's LandedEvent).
class EnemyLandingSystem : public ecs::BaseSystem<
    ecs::Components<bullethell::Enemy, physics::Collider2D, physics::RigidBody>,
    ecs::Resources<>,
    ecs::Events<physics::LandedEvent>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
