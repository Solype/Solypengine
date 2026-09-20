#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/Entity.hpp"
#include "components/Transform.hpp"

// Snaps the camera's own position onto the target's every frame — lets
// the player wander the arena instead of being confined to the window.
class CameraFollowSystem : public ecs::BaseSystem<
    ecs::Components<ecs::Transform>
> {
public:
    CameraFollowSystem(ecs::entity target, ecs::entity camera);

    void execute(float dt, Accessor sys_con, ecs::Command &command) override;

private:
    ecs::entity _target;
    ecs::entity _camera;
};
