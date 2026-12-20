#pragma once

#include "Level.hpp"

// The targets' bodies jerk when they're hit.
SYSTEM(TargetSystem, ecs::Components<ecs::Transform, components3d::BoneRotations, tactical::Target>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};
