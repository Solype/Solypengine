#pragma once

#include "Stats.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputEvents.hpp"
#include "input/KeyCode.hpp"
#include "input/MouseButton.hpp"
#include "components/Velocity.hpp"
#include <numbers>

// Third-person controls: horizontal mouse movement turns the player
// (yaw), and the camera follows that facing (CameraFollowSystem copies
// the rotation, RaylibRenderSystem sits behind it). ZQSD moves relative
// to that facing — Z always toward where the camera looks — and holding
// the left mouse button fires PlayerBullet entities straight ahead at a
// fixed rate. Does nothing once Stats::game_over is set.
class PlayerControlSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, physics::Velocity>,
    ecs::Resources<
        input::ButtonInput<input::KeyCode>,
        input::ButtonInput<input::MouseButton>,
        bullethell::Stats
    >,
    ecs::Events<input::CursorMovedEvent>
> {
public:
    explicit PlayerControlSystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
    float _shoot_cooldown = 0.0f;
    // Facing angle in gameplay (x, y) space: forward = (cos, sin). Starts
    // at -90° so forward is (0, -1) — the same direction Z moved in back
    // when controls were screen-relative.
    float _yaw = -std::numbers::pi_v<float> / 2.0f;
};
