#pragma once

#include "Level.hpp"

// What the players look like, in the Style of each: a body for the others, and
// for this one while it picks its own; a weapon in its hands and in the hand of
// each robot. On a
// client, also what shows and stops the robots, crates and charges it only
// knows the place of.
SYSTEM(AppearanceSystem,
    ecs::Components<ecs::Transform, ecs::GlobalTransform, components3d::MeshRenderer, components3d::SkeletalAnimation, components3d::Pose,
        components3d::BoneRotations, components3d::AnimationLayers, components3d::AttachToBone, components3d::NotOccluding, components3d::Cuboid, components3d::MaterialColors, physics::Collider3D, tactical::Soldier, tactical::SoldierBody, tactical::Target,
        tactical::HeldWeapon, tactical::Weapon, tactical::WeaponModel, tactical::SightModel, tactical::Crate, tactical::Charge>,
    ecs::Resources<tactical::Level>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};
