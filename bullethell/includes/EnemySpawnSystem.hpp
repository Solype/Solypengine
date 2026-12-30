#pragma once

#include "ArenaControls.hpp"
#include "Dungeon.hpp"
#include "GameFlow.hpp"
#include "Health.hpp"
#include "NetPlayers.hpp"
#include "World.hpp"
#include "components/RigidBody3D.hpp"
#include "ecs/Declare.hpp"
#include "components/Transform.hpp"
#include <random>

// Drops one enemy from the sky on a fixed interval, landing somewhere in
// a ring around a player (one at random, online) (the 3D physics does the falling — it's a
// physics::RigidBody3D from the start), inactive until it touches down
// (see EnemyLandingSystem). Only while the world runs, and while
// ArenaControls::auto_spawn is on (the terminal's ROBOTS switch).
// Never on the dungeon's walls.
// Online it runs whatever the host's menu shows (see world_running).
SYSTEM(EnemySpawnSystem,
    ecs::Components<ecs::RdComp<ecs::Transform, physics::RigidBody3D, bullethell::PlayerAvatar, bullethell::Health>, ecs::RWComp<>>,
    ecs::Resources<bullethell::World, bullethell::GameFlow, bullethell::ArenaControls, bullethell::Dungeon>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    float _spawn_timer = 0.0f;
    // Only ever touched by this system's own execute() — see
    // SpawnOnClickSystem for the same reasoning.
    std::mt19937 _rng{std::random_device{}()};
};
