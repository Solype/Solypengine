#pragma once

#include "Enemy.hpp"
#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "game/Transform.hpp"

// Drifts every Enemy slowly downward, has each one fire an EnemyBullet
// aimed at the player's current position on its own timer, and deletes
// any enemy that drifts past the bottom of the arena unfought. Frozen
// entirely once Stats::game_over is set.
class EnemyAISystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, bullethell::Enemy>,
    ecs::Resources<bullethell::Stats>
> {
public:
    explicit EnemyAISystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
};
