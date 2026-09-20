#pragma once

#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "graphics/AssetStore.hpp"
#include <random>
#include <string>

// Spawns one enemy at a random X near the top of the arena on a fixed
// interval, animated from the Brittle Archer sprite sheet. Stops once
// Stats::game_over is set, so the scene doesn't keep growing after the
// run has ended.
//
// Takes the texture's path, not a pre-resolved AssetId: AssetStore
// already caches by path (register_asset returns the same id for the
// same path instead of reloading), so there's no need for whoever
// constructs this system to resolve the id up front and keep track of it
// themselves — this system just asks for the texture by name whenever it
// spawns an enemy.
class EnemySpawnSystem : public ecs::BaseSystem<
    ecs::Components<>,
    ecs::Resources<bullethell::Stats, assets::AssetStore>
> {
public:
    explicit EnemySpawnSystem(std::string archer_texture_path);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    // const: register_asset<T>(Args&&...) is a .cpp-only template,
    // explicitly instantiated only for `const std::string&` — passing a
    // non-const std::string& deduces a different (never-instantiated)
    // Args and fails to link. See DemoGame::on_init for the same caveat.
    const std::string _archer_texture_path;
    float _spawn_timer = 0.0f;
    // Only ever touched by this system's own execute() — see
    // SpawnOnClickSystem for the same reasoning.
    std::mt19937 _rng{std::random_device{}()};
};
