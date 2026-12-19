#include "HudSystem.hpp"
#include "PlayerControlSystem.hpp"
#include "ecs/Command.hpp"
#include <algorithm>
#include <string>

void HudSystem::setup(ecs::SystemSetup& setup)
{
    setup.after<PlayerControlSystem>();
}

void HudSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto values = sys_con.resource<ui::Values>();
    auto world = sys_con.resource<bullethell::World>();
    auto flow = sys_con.resource<bullethell::GameFlow>();
    auto stats = sys_con.resource<bullethell::Stats>();
    if (!values.is_valid() || !world.is_valid() || !flow.is_valid() || !stats.is_valid())
        return;

    values->set("time", stats->survived_time);
    values->set("kills", stats->kills);
    values->set("level", flow->level);
    auto &health = sys_con.get<bullethell::Health>(world->player);
    values->set("health", health && health->max > 0
        ? static_cast<float>(std::max(health->current, 0)) / static_cast<float>(health->max) : 0.0f);

    std::string subtitle;
    if (auto network = sys_con.resource<net::Network>(); network.is_valid()) {
        subtitle = network->status();
        values->set("server", network->summary().address);
    }
    // A level that couldn't be opened, above all.
    if (auto scenes = sys_con.resource<scenes::Scenes>(); scenes.is_valid() && !scenes->error().empty())
        subtitle = "Impossible d'ouvrir " + scenes->error();
    values->set("subtitle", subtitle.empty() ? "Une démo Solypengine" : subtitle);
}
