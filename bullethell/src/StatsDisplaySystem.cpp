#include "StatsDisplaySystem.hpp"
#include "ecs/Command.hpp"
#include <cstdio>

StatsDisplaySystem::StatsDisplaySystem(ecs::entity stats_text)
    : _stats_text(stats_text)
{
}

void StatsDisplaySystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    auto stats = sys_con.resource<bullethell::Stats>();
    if (!stats.is_valid())
        return;

    if (!stats->game_over)
        stats->survived_time += dt;

    auto &text = sys_con.get<components2d::Text>(_stats_text);
    if (!text)
        return;

    char buffer[160];
    std::snprintf(buffer, sizeof(buffer), "%sTime: %.1fs   Kills: %d   Entities: %zu%s",
        stats->game_over ? "GAME OVER - " : "",
        stats->survived_time, stats->kills,
        sys_con.entity_count(),
        stats->game_over ? "   (Enter to restart)" : "");
    text->content = buffer;
}
