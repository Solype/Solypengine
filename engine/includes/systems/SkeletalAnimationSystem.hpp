#pragma once

#include "ecs/BaseSystem.hpp"
#include "graphics/components3d.hpp"

// Advances every playing SkeletalAnimation's time by dt * speed. Only the
// clock lives here: how many frames a clip has is backend data (it comes
// from the loaded model file), so turning time into a pose — looping or
// clamping included — is the renderer's job.
class SkeletalAnimationSystem : public ecs::BaseSystem<
    ecs::Components<components3d::SkeletalAnimation>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
