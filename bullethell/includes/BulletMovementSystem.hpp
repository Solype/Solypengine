#pragma once

#include "Bullet.hpp"
#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "game/Transform.hpp"

// Advances every bullet (player's and enemies') by its own velocity, and
// deletes any that drift out of the arena — otherwise they'd accumulate
// forever. Frozen entirely once Stats::game_over is set.
class BulletMovementSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, bullethell::PlayerBullet, bullethell::EnemyBullet>,
    ecs::Resources<bullethell::Stats>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
