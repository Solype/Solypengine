#pragma once

#include "GameFlow.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"
#include <random>

// Drops one enemy from the sky on a fixed interval, landing somewhere in
// a ring around the player (engine gravity does the falling — see
// physics::Airborne), inactive until it touches down (see
// EnemyLandingSystem). Only while GameFlow is Playing.
class EnemySpawnSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform>,
    ecs::Resources<bullethell::GameFlow>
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
