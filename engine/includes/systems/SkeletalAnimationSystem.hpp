#pragma once

#include "animation/Pose.hpp"
#include "ecs/BaseSystem.hpp"
#include "graphics/components3d.hpp"

// Advances every playing SkeletalAnimation's and layer's time by dt * speed.
// Only the clocks: turning time into a pose, looping or clamping included,
// is PoseSystem's job for an entity with a Pose, the renderer's otherwise.
class SkeletalAnimationSystem : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<>, ecs::RWComp<components3d::SkeletalAnimation, components3d::AnimationLayers>>
> {
public:
    void execute(float dt, Accessor sys_con, ecs::Command &command) override;
};
