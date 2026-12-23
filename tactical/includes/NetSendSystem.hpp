#pragma once

#include "Net.hpp"
#include "components/RigidBody3D.hpp"
#include "ecs/EngineState.hpp"
#include "input/PlayerInput.hpp"

// What the others must know, at the end of a tick (Net.hpp). Client: keeps
// what it did, to be corrected later.
SYSTEM(NetSendSystem,
    ecs::Components<ecs::Transform, input::PlayerInput, physics::RigidBody3D, tactical::Soldier, tactical::Weapon, tactical::Stance,
        tactical::Health, tactical::Mission>,
    ecs::Resources<tactical::Level, net::Network, net::Replication, ecs::EngineState>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};
