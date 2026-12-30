#pragma once

#include "GameFlow.hpp"
#include "World.hpp"
#include "components/GlobalTransform.hpp"
#include "ecs/Declare.hpp"
#include "graphics/components3d.hpp"
#include "input/PlayerInput.hpp"

// The player's view follows the mouse at every frame, the simulation only at
// every tick: tilts the camera to the pitch axis (input::PlayerInput, see
// bullethell::controls) and turns the player, as drawn, to the yaw axis
// (ecs::DrawnRotation). The camera is a child of the player
// (GlobalTransform::_parent): it turns with it.
SYSTEM(CameraFollowSystem,
    ecs::Components<ecs::RdComp<input::PlayerInput>, ecs::RWComp<components3d::Camera, ecs::DrawnRotation>>,
    ecs::Resources<bullethell::World, bullethell::GameFlow>)
{
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
