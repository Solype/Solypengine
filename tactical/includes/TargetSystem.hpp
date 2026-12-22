#pragma once

#include "Level.hpp"

// The robots' bodies jerk when they're hit, their arm goes up, and those hit in
// the legs stay down.
SYSTEM(TargetSystem, ecs::Components<ecs::Transform, components3d::BoneRotations, components3d::AnimationLayers,
    components3d::SkeletalAnimation, tactical::Target>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};
