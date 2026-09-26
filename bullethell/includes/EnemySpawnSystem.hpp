#pragma once

#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"
#include <random>

// Drops one enemy from the sky on a fixed interval, landing somewhere in
// a ring around the player (engine gravity does the falling — see
// physics::Airborne), inactive until it touches down (see
// EnemyLandingSystem). Stops once Stats::game_over is set, so the scene
// doesn't keep growing after the run has ended.
class EnemySpawnSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform>,
    ecs::Resources<bullethell::Stats>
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
