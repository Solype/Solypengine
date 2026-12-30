#pragma once

#include "GameFlow.hpp"
#include "World.hpp"
#include "ecs/Declare.hpp"
#include "components/Transform.hpp"
#include "components/RigidBody3D.hpp"
#include "input/PlayerInput.hpp"

// Third-person controls, driven by the player's input::PlayerInput (filled
// by PlayerInputSystem, see bullethell::controls for the bits): the
// player faces its yaw axis, and the camera follows that facing
// (CameraFollowSystem, at every frame; RaylibRenderSystem sits behind
// it). Forward/back/left/right move relative to that facing — forward
// always toward where the camera looks — by setting the player's
// physics::RigidBody3D horizontal velocity (gravity keeps the vertical
// one), jump works while standing on something, and holding fire shoots
// PlayerBullet entities straight ahead at a fixed rate. Does nothing
// outside GameFlow's Playing phase.
SYSTEM(PlayerControlSystem,
    ecs::Components<ecs::RdComp<input::PlayerInput>, ecs::RWComp<ecs::Transform, physics::RigidBody3D>>,
    ecs::Resources<bullethell::World, bullethell::GameFlow>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    float _shoot_cooldown = 0.0f;
};
