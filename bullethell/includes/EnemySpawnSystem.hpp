#pragma once

#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "graphics/RenderId.hpp"
#include <random>

// Spawns one enemy at a random X near the top of the arena on a fixed
// interval, animated from the Brittle Archer sprite sheet. Stops once
// Stats::game_over is set, so the scene doesn't keep growing after the
// run has ended.
class EnemySpawnSystem : public ecs::BaseSystem<
    ecs::Components<>,
    ecs::Resources<bullethell::Stats>
> {
public:
    explicit EnemySpawnSystem(renderer::AssetId archer_texture);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    renderer::AssetId _archer_texture;
    float _spawn_timer = 0.0f;
    // Only ever touched by this system's own execute() — see
    // SpawnOnClickSystem for the same reasoning.
    std::mt19937 _rng{std::random_device{}()};
};
