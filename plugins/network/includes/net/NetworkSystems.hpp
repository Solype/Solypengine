#pragma once

#include "ecs/BaseSystem.hpp"
#include "net/Network.hpp"

// The network plugin's systems. Game systems that read net::Message or
// net::PeerEvent should depend on NetworkReceiveSystem
// (find_system<net::NetworkReceiveSystem>()), and nothing needs to run
// before NetworkSendSystem: it is an Update system, after every tick.
namespace net {

// Game, every tick, first thing: drains what the transport received
// (its thread queued it meanwhile), runs the handshakes and timeouts, and
// publishes this tick's net::PeerEvent and net::Message events. Logs
// connections and disconnections on stdout.
class NetworkReceiveSystem : public ecs::BaseSystem<
    ecs::Components<>,
    ecs::Resources<Network>,
    ecs::Events<PeerEvent, Message>
> {
public:
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

// Update, once per frame after the ticks: sends what the game queued this
// frame, plus heartbeats and reliable resends.
class NetworkSendSystem : public ecs::BaseSystem<ecs::Components<>, ecs::Resources<Network>> {
public:
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

// Shutdown: tells the other end we're leaving, so it doesn't wait for a
// timeout.
class NetworkShutdownSystem : public ecs::BaseSystem<ecs::Components<>, ecs::Resources<Network>> {
public:
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Shutdown; }
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

}
