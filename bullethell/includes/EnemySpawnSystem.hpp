#pragma once

#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"
#include "graphics/AssetStore.hpp"
#include "graphics/LazyAsset.hpp"
#include "graphics/WindowInfo.hpp"
#include <random>

// Spawns one enemy just outside the visible window, in a random
// direction all the way around the player (not just from the top) — at
// a distance from the player, not a fixed world position, since the
// camera now follows the player wherever it wanders — on a fixed
// interval, animated from the Brittle Archer sprite sheet. Stops once
// Stats::game_over is set, so the scene doesn't keep growing after the
// run has ended.
//
// Takes the texture's path, not a pre-resolved AssetId: LazyAsset
// resolves it into one at most once (the first time it's actually
// needed) and caches the result itself, so nothing has to pre-load it
// during setup or keep track of the id.
class EnemySpawnSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform>,
    ecs::Resources<bullethell::Stats, assets::AssetStore, renderer::WindowInfo>
> {
public:
    EnemySpawnSystem(ecs::entity player, std::string archer_texture_path);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
    assets::LazyAsset<assets::TextureAsset> _archer_texture;
    float _spawn_timer = 0.0f;
    // Only ever touched by this system's own execute() — see
    // SpawnOnClickSystem for the same reasoning.
    std::mt19937 _rng{std::random_device{}()};
};
