#pragma once

#include "Level.hpp"
#include "ecs/EngineState.hpp"
#include "input/ButtonInput.hpp"
#include "input/KeyCode.hpp"
#include "net/Network.hpp"
#include "ui/Values.hpp"

// The menus (add_menus, Hud.hpp): which one is shown, and what their buttons
// do. Hosting, joining and leaving restart the network then the game, as
// on_init is where it takes its role; ui::Values keeps the settings across.
SYSTEM(MenuSystem, ecs::Components<>,
    ecs::Resources<tactical::Level, net::Network, ecs::EngineState, input::ButtonInput<input::KeyCode>, ui::Values, ui::Clicks>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;

private:
    // False when it can't, which the main menu then tells.
    bool restart_network(Accessor& sys, net::Mode mode, std::string const& address = {});
    void activate(Accessor& sys, tactical::Level& level, std::string const& action);
};
