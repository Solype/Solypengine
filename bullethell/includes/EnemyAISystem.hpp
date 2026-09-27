#pragma once

#include "Enemy.hpp"
#include "GameFlow.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"
#include "components/Velocity.hpp"
#include "components/Collider2D.hpp"
#include "components/RigidBody.hpp"
#include "components/Airborne.hpp"
#include "graphics/components3d.hpp"
#include "spatialgrid/SpatialGrid.hpp"

// Sets every Enemy's Velocity to steer it toward the player's current
// position (MovementSystem does the actual moving) and turns it to face
// the player, has each one fire an EnemyBullet aimed the same way on its
// own timer (playing its punch clip, then back to walking), and deletes
// any enemy that ends up way outside the arena (shouldn't happen in
// normal play, since it's always heading for the player — just a safety
// net). Skips enemies still falling in or already dying. Frozen entirely
// outside GameFlow's Playing phase.
//
// Before committing to that toward-the-player velocity, an enemy already
// touching another RigidBody enemy has the into-the-neighbor component of
// it deflected away (see the .cpp) — otherwise every enemy re-aims
// straight at the player every single frame regardless of who it's
// already pressed against, fighting CollisionSystem's push-apart forever
// and turning a converging swarm into a jittering, near-fully-overlapped
// pile instead of letting it spread out around the player.
class EnemyAISystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, bullethell::Enemy, bullethell::Dying, physics::Velocity, physics::Collider2D, physics::RigidBody, physics::Airborne, components3d::SkeletalAnimation>,
    ecs::Resources<bullethell::GameFlow, physics::SpatialGrid>
> {
public:
    explicit EnemyAISystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
};
