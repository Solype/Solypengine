#pragma once

#include "Bullet.hpp"
#include "Enemy.hpp"
#include "GameFlow.hpp"
#include "Health.hpp"
#include "Prop.hpp"
#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/EngineState.hpp"
#include "ecs/Entity.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/ButtonInput.hpp"
#include "input/KeyCode.hpp"
#include "input/InputBindings.hpp"
#include "input/PlayerInput.hpp"

// The game's state machine: main menu -> playing <-> paused, playing ->
// game over (PlayerHitSystem triggers that one) -> replay / main menu.
//
// Handles menu navigation (Z/S or arrows, Enter) and Escape (pause /
// resume), starts and resets runs, counts survived time, and applies
// what each phase means to the engine every frame: the simulation only
// runs while Playing (EngineState::time_scale 0 otherwise — everything
// dt-driven freezes, from movement to gravity to spawn timers), the
// cursor is locked for mouse-look while Playing and free on menus, the
// player's keyboard and mouse bindings only work while Playing, and the
// Quit entry asks the engine to stop.
class GameFlowSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, physics::RigidBody3D, bullethell::Health, bullethell::Enemy, bullethell::PlayerBullet, bullethell::EnemyBullet, bullethell::Prop, input::PlayerInput, input::InputBindings>,
    ecs::Resources<
        bullethell::GameFlow,
        bullethell::Stats,
        ecs::EngineState,
        renderer::WindowInfo,
        input::ButtonInput<input::KeyCode>
    >
> {
public:
    // Online (GameFlow::online), the menus are local: they never stop
    // time, the server keeps simulating for everyone else. `client`: the
    // world is the server's, a new run leaves it alone.
    explicit GameFlowSystem(ecs::entity player, bool client = false);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    // Wipes enemies/bullets, puts the player back at the origin at full
    // health, facing and looking the way it started, every Prop back where
    // the level placed it, zeroes the scores. A client only turns its
    // view back.
    void reset_run(Accessor &sys_con, ecs::Command &command);

    ecs::entity _player;
    bool _client = false;
};
