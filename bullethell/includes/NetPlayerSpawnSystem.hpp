#pragma once

#include "Avatar.hpp"
#include "ecs/Declare.hpp"
#include "net/Network.hpp"
#include "net/Replication.hpp"

namespace bullethell {

// Server, every tick: a player body for each client that connects (spread
// around the start), deleted when it leaves.
SYSTEM(NetPlayerSpawnSystem,
    ecs::Components<ecs::RdComp<net::Owner, PlayerAvatar>, ecs::RWComp<>>,
    ecs::Resources<net::Network>,
    ecs::Events<net::PeerEvent>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

}
