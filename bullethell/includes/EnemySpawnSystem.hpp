#pragma once

#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include <random>

// Spawns one enemy at a random X near the top of the arena on a fixed
// interval. Stops once Stats::game_over is set, so the scene doesn't keep
// growing after the run has ended.
class EnemySpawnSystem : public ecs::BaseSystem<
    ecs::Components<>,
    ecs::Resources<bullethell::Stats>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    float _spawn_timer = 0.0f;
    // Only ever touched by this system's own execute() — see
    // SpawnOnClickSystem for the same reasoning.
    std::mt19937 _rng{std::random_device{}()};
};
