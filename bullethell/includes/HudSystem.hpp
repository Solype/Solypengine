#pragma once

#include "GameFlow.hpp"
#include "Health.hpp"
#include "Stats.hpp"
#include "World.hpp"
#include "ecs/Declare.hpp"
#include "components/Transform.hpp"
#include "components/components2d.hpp"
#include "net/Network.hpp"
#include "scenes/Scenes.hpp"

// Everything drawn on screen that isn't the 3D world: the in-game HUD
// (scores, health bar, controls reminder) and the menu/pause/game-over
// screens (dimmed backdrop, title, subtitle, entries, key hints). All of
// it is plain 2d components — with a 3D camera active, the renderer draws
// those as a screen-space overlay.
//
// The entities are created once (create_hud, from on_init); every
// frame this only rewrites their text/size/color and shows or hides them
// for the current GameFlow phase.
SYSTEM(HudSystem,
    ecs::Components<ecs::Transform, components2d::Text, components2d::Rect, components2d::Visibility, bullethell::Health>,
    ecs::Resources<bullethell::World, bullethell::GameFlow, bullethell::Stats, net::Network, scenes::Scenes>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    void set_visible(Accessor &sys_con, ecs::entity entity, bool visible);
    void set_text(Accessor &sys_con, ecs::entity entity, char const *content);
};
