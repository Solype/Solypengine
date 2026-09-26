#pragma once

#include "Bullet.hpp"
#include "GameFlow.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"

// Deletes any bullet (player's or enemies') that drifts too far from the
// player — otherwise they'd accumulate forever. Relative to the player,
// not a fixed world position, since the camera follows the player
// wherever it wanders. Movement itself is handled by the engine's native
// MovementSystem, from the Velocity each bullet was spawned with. Frozen
// entirely outside GameFlow's Playing phase.
class BulletCleanupSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, bullethell::PlayerBullet, bullethell::EnemyBullet>,
    ecs::Resources<bullethell::GameFlow>
> {
public:
    explicit BulletCleanupSystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
};
