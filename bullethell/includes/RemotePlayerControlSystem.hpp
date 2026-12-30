#pragma once

#include "Avatar.hpp"
#include "components/RigidBody3D.hpp"
#include "components/Transform.hpp"
#include "ecs/Declare.hpp"
#include "input/PlayerInput.hpp"
#include "net/Network.hpp"
#include "net/Replication.hpp"

namespace bullethell {

// Server, every tick: drives the clients' players from the inputs they
// sent, and fires for them (the host's own goes through
// PlayerControlSystem).
SYSTEM(RemotePlayerControlSystem,
    ecs::Components<ecs::RdComp<input::PlayerInput, net::Owner, PlayerAvatar>, ecs::RWComp<ecs::Transform, physics::RigidBody3D, Gun>>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

}
