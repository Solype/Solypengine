#pragma once

#include "ArenaControls.hpp"
#include "GameFlow.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"
#include "graphics/RenderId.hpp"
#include <random>

// Drops one enemy from the sky on a fixed interval, landing somewhere in
// a ring around the player (the 3D physics does the falling — it's a
// physics::RigidBody3D from the start), inactive until it touches down
// (see EnemyLandingSystem). Only while GameFlow is Playing, and while
// ArenaControls::auto_spawn is on — plus one per
// ArenaControls::spawn_requests (the terminal's button), right away.
class EnemySpawnSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform>,
    ecs::Resources<bullethell::GameFlow, bullethell::ArenaControls>
> {
public:
    // `robot_model`: the enemy's assets::ModelAsset, registered up front
    // (on_init) so it's already loaded by the time the first one drops.
    EnemySpawnSystem(ecs::entity player, renderer::AssetId robot_model);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
    renderer::AssetId _robot_model;
    float _spawn_timer = 0.0f;
    // Only ever touched by this system's own execute() — see
    // SpawnOnClickSystem for the same reasoning.
    std::mt19937 _rng{std::random_device{}()};
};
