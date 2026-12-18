#pragma once

#include "World.hpp"
#include "ecs/Declare.hpp"
#include "graphics/components3d.hpp"
#include "input/PlayerInput.hpp"

// Tilts the player's camera to its pitch axis (input::PlayerInput, see
// bullethell::controls). Position and facing need no system: the camera
// entity is a child of the player (GlobalTransform::_parent), so it moves
// and turns with it, and RaylibRenderSystem's third-person camera sits
// behind whichever way it faces.
SYSTEM(CameraFollowSystem,
    ecs::Components<components3d::Camera, input::PlayerInput>,
    ecs::Resources<bullethell::World>)
{
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
