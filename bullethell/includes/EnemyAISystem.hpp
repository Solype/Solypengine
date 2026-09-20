#pragma once

#include "Enemy.hpp"
#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"
#include "components/Velocity.hpp"

// Sets every Enemy's Velocity to steer it straight toward the player's
// current position (MovementSystem does the actual moving), has each one
// fire an EnemyBullet aimed the same way on its own timer, and deletes
// any enemy that ends up way outside the arena (shouldn't happen in
// normal play, since it's always heading for the player — just a safety
// net). Frozen entirely once Stats::game_over is set.
class EnemyAISystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, bullethell::Enemy, physics::Velocity>,
    ecs::Resources<bullethell::Stats>
> {
public:
    explicit EnemyAISystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
};
