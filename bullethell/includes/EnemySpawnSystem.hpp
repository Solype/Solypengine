#pragma once

#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"
#include "graphics/WindowInfo.hpp"
#include <random>

// Spawns one enemy just outside the visible window, in a random
// direction all the way around the player (not just from the top) — at
// a distance from the player, not a fixed world position, since the
// camera now follows the player wherever it wanders — on a fixed
// interval. Stops once Stats::game_over is set, so the scene doesn't
// keep growing after the run has ended.
class EnemySpawnSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform>,
    ecs::Resources<bullethell::Stats, renderer::WindowInfo>
> {
public:
    explicit EnemySpawnSystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
    float _spawn_timer = 0.0f;
    // Only ever touched by this system's own execute() — see
    // SpawnOnClickSystem for the same reasoning.
    std::mt19937 _rng{std::random_device{}()};
};
