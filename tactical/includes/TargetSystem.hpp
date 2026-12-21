#pragma once

#include "Level.hpp"

// The robots' bodies jerk when they're hit, and their arm goes up.
SYSTEM(TargetSystem, ecs::Components<ecs::Transform, components3d::BoneRotations, tactical::Target>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};
