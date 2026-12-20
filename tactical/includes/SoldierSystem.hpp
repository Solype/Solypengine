#pragma once

#include "Level.hpp"
#include "components/RigidBody3D.hpp"
#include "input/PlayerInput.hpp"

// Walks, from the player's input.
SYSTEM(SoldierSystem,
    ecs::Components<input::PlayerInput, physics::RigidBody3D, tactical::Weapon>,
    ecs::Resources<tactical::Level>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};
