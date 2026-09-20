#pragma once

#include "Bullet.hpp"
#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "game/Transform.hpp"

// Deletes any bullet (player's or enemies') that drifts out of the arena
// — otherwise they'd accumulate forever. Movement itself is handled by
// the engine's native MovementSystem, from the Velocity each bullet was
// spawned with. Frozen entirely once Stats::game_over is set.
class BulletCleanupSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, bullethell::PlayerBullet, bullethell::EnemyBullet>,
    ecs::Resources<bullethell::Stats>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
