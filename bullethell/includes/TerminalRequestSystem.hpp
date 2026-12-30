#pragma once

#include "ArenaControls.hpp"
#include "Avatar.hpp"
#include "Health.hpp"
#include "ecs/Declare.hpp"
#include "net/Network.hpp"
#include "net/Replication.hpp"
#include <unordered_map>

namespace bullethell {

// Server, every tick: carries out the terminal entries clients used —
// night, a heal for that client's player (once per kHealCooldown each), a
// robot, a new dungeon. The camera pan stays the client's own business.
SYSTEM(TerminalRequestSystem,
    ecs::Components<ecs::RdComp<net::Owner, PlayerAvatar>, ecs::RWComp<Health>>,
    ecs::Resources<ArenaControls>,
    ecs::Events<net::Message, net::PeerEvent>)
{
    static void setup(ecs::SystemSetup& setup);
    static constexpr float kHealCooldown = 15.0f;
    void execute(float dt, Accessor sys, ecs::Command& command) override;

private:
    std::unordered_map<net::ClientId, float> _heal_cooldown;
};

}
