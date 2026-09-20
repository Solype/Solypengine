#pragma once

#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"
#include "graphics/WindowInfo.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputEvents.hpp"
#include "input/KeyCode.hpp"
#include "input/MouseButton.hpp"
#include "components/Velocity.hpp"

// ZQSD sets the player's Velocity (MovementSystem does the actual
// moving); holding the left mouse button fires PlayerBullet entities
// toward the cursor at a fixed rate (the player's own rotation follows
// the aim direction too, so it's visible, not just felt). Does nothing
// once Stats::game_over is set.
class PlayerControlSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, physics::Velocity>,
    ecs::Resources<
        input::ButtonInput<input::KeyCode>,
        input::ButtonInput<input::MouseButton>,
        bullethell::Stats,
        renderer::WindowInfo
    >,
    ecs::Events<input::CursorMovedEvent>
> {
public:
    explicit PlayerControlSystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
    float _shoot_cooldown = 0.0f;
    // Cursor only sends events when it moves, so the last known position
    // has to be cached across frames — same reasoning as
    // SpawnOnClickSystem's own _cursor_x/_cursor_y.
    float _cursor_x = 0.0f;
    float _cursor_y = 0.0f;
};
