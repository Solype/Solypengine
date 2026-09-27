#pragma once

#include "GameFlow.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"
#include "input/ButtonInput.hpp"
#include "input/InputEvents.hpp"
#include "input/KeyCode.hpp"
#include "input/MouseButton.hpp"
#include "components/RigidBody3D.hpp"
#include "graphics/components3d.hpp"
#include <numbers>

// Third-person controls: horizontal mouse movement turns the player
// (yaw), and the camera follows that facing (CameraFollowSystem copies
// the rotation, RaylibRenderSystem sits behind it); vertical mouse
// movement tilts the camera (its components3d::Camera::pitch). ZQSD moves
// relative to that facing — Z always toward where the camera looks — by
// setting the player's physics::RigidBody3D horizontal velocity (gravity
// keeps the vertical one), Space jumps while standing on something, and
// holding the left mouse button fires PlayerBullet entities straight ahead
// at a fixed rate. Does nothing outside GameFlow's Playing phase.
class PlayerControlSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, physics::RigidBody3D, components3d::Camera>,
    ecs::Resources<
        input::ButtonInput<input::KeyCode>,
        input::ButtonInput<input::MouseButton>,
        bullethell::GameFlow
    >,
    ecs::Events<input::CursorMovedEvent>
> {
public:
    PlayerControlSystem(ecs::entity player, ecs::entity camera);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
    ecs::entity _camera;
    float _shoot_cooldown = 0.0f;
    // Facing angle in gameplay (x, y) space: forward = (cos, sin). Starts
    // at -90° so forward is (0, -1) — the same direction Z moved in back
    // when controls were screen-relative.
    float _yaw = -std::numbers::pi_v<float> / 2.0f;
    // Frames of mouse motion still to ignore. The cursor is only locked
    // while playing (GameFlowSystem), and locking it recenters it — that
    // jump shows up as mouse movement, which would snap the view sideways
    // on every resume. The lock is applied by the renderer at the END of
    // the first Playing frame, so the jump lands in the frame after:
    // both are dropped.
    int _mouse_frames_to_skip = 0;
};
