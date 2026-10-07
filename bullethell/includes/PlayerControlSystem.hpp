#pragma once

#include "GameFlow.hpp"
#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"
#include "components/RigidBody3D.hpp"
#include "input/PlayerInput.hpp"

// Third-person controls, driven by the player's input::PlayerInput (filled
// by PlayerInputSystem, see bullethell::controls for the bits): the
// player faces its yaw axis, and the camera follows that facing
// (CameraFollowSystem copies the rotation, RaylibRenderSystem sits behind
// it). Forward/back/left/right move relative to that facing — forward
// always toward where the camera looks — by setting the player's
// physics::RigidBody3D horizontal velocity (gravity keeps the vertical
// one), jump works while standing on something, and holding fire shoots
// PlayerBullet entities straight ahead at a fixed rate. Does nothing
// outside GameFlow's Playing phase.
class PlayerControlSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, physics::RigidBody3D, input::PlayerInput>,
    ecs::Resources<bullethell::GameFlow>
> {
public:
    explicit PlayerControlSystem(ecs::entity player);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _player;
    float _shoot_cooldown = 0.0f;
};
