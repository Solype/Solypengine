#pragma once

#include "GameFlow.hpp"
#include "Stats.hpp"
#include "World.hpp"
#include "ecs/Declare.hpp"
#include "ecs/EngineState.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/ButtonInput.hpp"
#include "input/KeyCode.hpp"
#include "input/InputBindings.hpp"
#include "net/Network.hpp"
#include "scenes/Scenes.hpp"
#include "ui/Values.hpp"
#include <string>

// The game's state machine: main menu -> playing <-> paused, playing ->
// game over (PlayerHitSystem triggers that one) -> replay / main menu;
// main menu -> join (typing the server's address) -> back.
//
// Handles what the screens' buttons ask for (ui::Clicks: the actions in
// scenes/ui_*.json) and Escape (pause / resume, back), adds the phase's
// screen over the level (scenes::Scenes), starts runs, counts survived time, and applies what each phase
// means to the engine every frame: solo, the simulation only runs while
// Playing and behind the main menu, a scene of its own (EngineState::
// time_scale 0 otherwise — everything dt-driven
// freezes, from movement to gravity to spawn timers), the cursor is
// locked for mouse-look while Playing and free on menus, the player's
// keyboard and mouse bindings only work while Playing, and the Quit
// entry asks the engine to stop.
//
// Online (GameFlow::online), the menus are local: they never stop time,
// the server keeps simulating for everyone else. On a client the world is
// the server's: a new run leaves it alone.
//
// Hosting, joining and leaving restart net::Network (Network::restart)
// and reload the game (EngineState::library_requests), whose on_init then
// builds the world for that role (see BulletHellGame). A client that
// loses its server, or never reaches it, goes back offline the same way,
// with the reason on the main menu (Network::status).
SYSTEM(GameFlowSystem,
    ecs::Components<input::InputBindings>,
    ecs::Resources<
        bullethell::World,
        bullethell::GameFlow,
        bullethell::Stats,
        ecs::EngineState,
        scenes::Scenes,
        renderer::WindowInfo,
        input::ButtonInput<input::KeyCode>,
        net::Network,
        ui::Clicks,
        ui::Values
    >,
    ecs::Events<net::PeerEvent>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    // Opens `scene`, over again if it's the one that is open: that's what
    // starts a run afresh (BulletHellGame.cpp). `phase` from then on.
    void go(Accessor &sys_con, std::string const& scene, bullethell::Phase phase);
    void activate(Accessor &sys_con, std::string const& action);
    // Those of the phase, and no other.
    void show_screens(Accessor &sys_con);
    // Restarts the network as `mode` (to `address` for a client) and asks
    // for the game's reload; false, with the reason in Network::status,
    // if the network couldn't start.
    bool restart_network(Accessor &sys_con, net::Mode mode, std::string const& address);
};
