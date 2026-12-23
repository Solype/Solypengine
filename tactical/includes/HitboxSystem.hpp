#pragma once

#include "Level.hpp"
#include "graphics/components3d.hpp"
#include "input/ButtonInput.hpp"
#include "input/KeyCode.hpp"

// F3 shows where bullets hit, as wires: the other players' capsules
// (capsules_of), from what is sent of them, and the robots' boxes. Never on a dedicated
// server.
SYSTEM(HitboxSystem,
    ecs::Components<tactical::HitboxWire, tactical::Soldier, tactical::Hitbox, physics::Collider3D, ecs::Transform, ecs::GlobalTransform,
        components3d::CuboidChunk, components3d::NotOccluding>,
    ecs::Resources<tactical::Level, input::ButtonInput<input::KeyCode>>)
{
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};
