#pragma once

#include "Net.hpp"
#include "audio/SoundQueue.hpp"
#include "components/RigidBody3D.hpp"
#include "ecs/EngineState.hpp"
#include "net/NetworkSystems.hpp"

// What came from the others, at the start of a tick (Net.hpp). Server: the
// players who come and go. Client: the building, what broke in it, what is to
// be seen and heard, and where its player really is.
SYSTEM(NetReceiveSystem,
    ecs::Components<ecs::Transform, net::Owner, net::LocalAvatar, tactical::Soldier, tactical::Weapon, tactical::Stance, tactical::Health,
        tactical::Mission>,
    ecs::Resources<tactical::Level, net::Network, ecs::EngineState, audio::SoundQueue>,
    ecs::Events<net::PeerEvent, net::Message>)
{
    static void setup(ecs::SystemSetup& setup);
    void execute(float dt, Accessor sys, ecs::Command& command) override;

private:
    static void serve(Accessor& sys, ecs::Command& command, tactical::Level& level);
    static void follow(Accessor& sys, ecs::Command& command, tactical::Level& level);
    static void show(Accessor& sys, ecs::Command& command, tactical::Level& level, tactical::Effect const& effect);
    // Its own player, from what the server says.
    static void correct(Accessor& sys, tactical::Level& level);
};
