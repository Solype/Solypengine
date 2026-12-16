#pragma once

#include "Bullet.hpp"
#include "Enemy.hpp"
#include "GameFlow.hpp"
#include "Health.hpp"
#include "Prop.hpp"
#include "Stats.hpp"
#include "World.hpp"
#include "ecs/Declare.hpp"
#include "ecs/EngineState.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/ButtonInput.hpp"
#include "scene/Scene.hpp"
#include "input/KeyCode.hpp"
#include "input/InputBindings.hpp"
#include "input/PlayerInput.hpp"
#include "net/Network.hpp"
#include <string>

// The game's state machine: main menu -> playing <-> paused, playing ->
// game over (PlayerHitSystem triggers that one) -> replay / main menu;
// main menu -> join (typing the server's address) -> back.
//
// Handles menu navigation (Z/S or arrows, Enter, and what
// MenuPointerSystem clicked) and Escape (pause / resume, back), starts
// and resets runs, counts survived time, and applies what each phase
// means to the engine every frame: solo, the simulation only runs while
// Playing (EngineState::time_scale 0 otherwise — everything dt-driven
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
    ecs::Components<ecs::Transform, physics::RigidBody3D, bullethell::Health, bullethell::Enemy, bullethell::PlayerBullet, bullethell::EnemyBullet, bullethell::Prop, ecs::SceneObject, input::PlayerInput, input::InputBindings>,
    ecs::Resources<
        bullethell::World,
        bullethell::GameFlow,
        bullethell::Stats,
        ecs::EngineState,
        ecs::Scene,
        renderer::WindowInfo,
        input::ButtonInput<input::KeyCode>,
        net::Network
    >,
    ecs::Events<net::PeerEvent>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    // Wipes enemies/bullets, puts the player back at the origin at full
    // health, facing and looking the way it started, every Prop back where
    // the scene places it, zeroes the scores. A client only turns its
    // view back.
    void reset_run(Accessor &sys_con, ecs::Command &command);
    void activate(Accessor &sys_con, ecs::Command &command, bullethell::MenuAction action);
    // Restarts the network as `mode` (to `address` for a client) and asks
    // for the game's reload; false, with the reason in Network::status,
    // if the network couldn't start.
    bool restart_network(Accessor &sys_con, net::Mode mode, std::string const& address);
};
