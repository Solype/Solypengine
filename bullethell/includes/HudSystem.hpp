#pragma once

#include "GameFlow.hpp"
#include "Health.hpp"
#include "Stats.hpp"
#include "World.hpp"
#include "ecs/Declare.hpp"
#include "net/Network.hpp"
#include "scenes/Scenes.hpp"
#include "ui/Values.hpp"

// Gives the screens what they show (ui::Values): time, kills, health (from
// 0 to 1), level, subtitle (the last error, if any), server. What they look
// like is in scenes/ui_*.json, which ones are there is GameFlowSystem's.
SYSTEM(HudSystem,
    ecs::Components<ecs::RdComp<bullethell::Health>, ecs::RWComp<>>,
    ecs::Resources<bullethell::World, bullethell::GameFlow, bullethell::Stats, net::Network, scenes::Scenes, ui::Values>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
