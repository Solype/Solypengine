#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"
#include "graphics/components3d.hpp"
#include "input/PlayerInput.hpp"

// Snaps the camera's own position AND rotation onto the target's every
// frame — lets the player wander the arena instead of being confined to
// the window, and (rotation) lets RaylibRenderSystem's 3D camera swing
// around behind whichever way the target is currently facing instead of
// always looking the same fixed direction, for a proper third-person
// feel. The camera's tilt follows the target's pitch axis (input::PlayerInput,
// see bullethell::controls).
class CameraFollowSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform, components3d::Camera, input::PlayerInput>
> {
public:
    CameraFollowSystem(ecs::entity target, ecs::entity camera);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _target;
    ecs::entity _camera;
};
