#include "ReplicateWorldSystem.hpp"
#include "NetPlayers.hpp"
#include "TerminalRequestSystem.hpp"
#include "ecs/Command.hpp"

namespace bullethell {

void ReplicateWorldSystem::setup(ecs::SystemSetup& setup)
{
    setup.only_if(is_server).after<TerminalRequestSystem>();
}

void ReplicateWorldSystem::execute(float, Accessor sys, ecs::Command& command)
{
    auto& replicated = sys.components<net::Replicated>();
    auto mark = [&](ecs::entity entity) {
        if (!replicated.contains(entity))
            command.add_component(entity, net::Replicated {});
    };
    for (auto [entity, enemy] : sys.query<Enemy>())
        mark(entity);
    for (auto [entity, bullet] : sys.query<PlayerBullet>())
        mark(entity);
    for (auto [entity, bullet] : sys.query<EnemyBullet>())
        mark(entity);
    for (auto [entity, prop] : sys.query<Prop>())
        mark(entity);

    auto stats = sys.resource<Stats>();
    auto controls = sys.resource<ArenaControls>();
    for (auto [entity, arena] : sys.query<ArenaState>()) {
        if (stats.is_valid()) {
            arena.survived_time = stats->survived_time;
            arena.kills = stats->kills;
        }
        if (controls.is_valid()) {
            arena.night = controls->night;
            arena.auto_spawn = controls->auto_spawn;
            arena.dungeon_seed = controls->dungeon_seed;
        }
    }
}

}
