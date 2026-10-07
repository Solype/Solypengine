#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "graphics/components3d.hpp"
#include "input/PlayerInput.hpp"

// Tilts the camera to the target's pitch axis (input::PlayerInput, see
// bullethell::controls). Position and facing need no system: the camera
// entity is a child of the target (GlobalTransform::_parent), so it moves
// and turns with it, and RaylibRenderSystem's third-person camera sits
// behind whichever way it faces.
class CameraFollowSystem : public ecs::BaseSystem<
    ecs::Components<components3d::Camera, input::PlayerInput>
> {
public:
    CameraFollowSystem(ecs::entity target, ecs::entity camera);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _target;
    ecs::entity _camera;
};
