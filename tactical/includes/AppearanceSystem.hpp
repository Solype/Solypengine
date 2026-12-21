#pragma once

#include "Level.hpp"

// What the others look like: a body and a weapon for each other player. On a
// client, also what shows and stops the robots, crates and charges it only
// knows the place of.
SYSTEM(AppearanceSystem,
    ecs::Components<ecs::Transform, ecs::GlobalTransform, components3d::MeshRenderer, components3d::SkeletalAnimation, components3d::Pose,
        components3d::BoneRotations, components3d::Cuboid, physics::Collider3D, tactical::Soldier, tactical::SoldierBody, tactical::Target,
        tactical::Crate, tactical::Charge>,
    ecs::Resources<tactical::Level>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};
