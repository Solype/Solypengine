#pragma once

#include "ecs/BaseSystem.hpp"
#include "ecs/EngineState.hpp"
#include "ecs/Registry.hpp"
#include "input/PlayerInput.hpp"
#include "net/Network.hpp"
#include "net/Replication.hpp"
#include <cstdint>
#include <unordered_map>

// The network plugin's systems. Game systems that read net::Message or
// net::PeerEvent, or the input::PlayerInput of entities clients own,
// should depend on NetworkReceiveSystem
// (find_system<net::NetworkReceiveSystem>()). The Update ones run in
// registration order: replication, then sending.
namespace net {

// Game, every tick: drains what the transport received (its thread queued
// it meanwhile), runs the handshakes and timeouts, and sorts the messages:
//   - snapshots (client) and their acknowledgements (server) go to the
//     net::Replication resource,
//   - inputs (server) are written into the input::PlayerInput of the
//     entity whose net::Owner sent them (the newest one wins; with an
//     InputBuffer, one at each tick),
//   - the game's own (kind >= kFirstGameMessage) become net::Message
//     events, next to the tick's net::PeerEvent events.
// Logs connections and disconnections on stdout.
class NetworkReceiveSystem : public ecs::BaseSystem<
    ecs::Components<ecs::RdComp<Owner, LocalAvatar>, ecs::RWComp<input::PlayerInput, InputBuffer>>,
    ecs::Resources<Network, Replication, ecs::EngineState>,
    ecs::Events<PeerEvent, Message>
> {
public:
    void execute(float dt, Accessor sys, ecs::Command& command) override;

private:
    std::unordered_map<ClientId, std::uint32_t> _last_input_tick;
};

// Update, once per frame:
//   - server, when a tick ran since the last time: captures every
//     net::Replicated entity, and sends each client what changed since the
//     last tick it acknowledged (Replication::snapshot_for);
//   - client: plays the snapshots back (Replication::present, or apply()
//     with --net-interp=off), then, when a tick ran, sends the PlayerInput
//     of its net::LocalAvatar and acknowledges the newest snapshot it
//     rebuilt.
// Does nothing without a net::Replication resource (the game emplaces
// it). Works on the registry directly, for the component types the game
// registered at run time: safe because Update systems run one at a time,
// on the main thread.
class ReplicationSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>, ecs::Resources<Network, Replication, ecs::EngineState>> {
public:
    explicit ReplicationSystem(ecs::registry& reg) : _reg(reg) {}
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float dt, Accessor sys, ecs::Command& command) override;

private:
    ecs::registry& _reg;
    std::uint64_t _last_tick = 0;
    bool _logged_first_snapshot = false;
};

// Update, once per frame after the ticks: sends what was queued this
// frame, plus heartbeats and reliable resends.
class NetworkSendSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>, ecs::Resources<Network>> {
public:
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Update; }
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

// Shutdown: tells the other end we're leaving, so it doesn't wait for a
// timeout.
class NetworkShutdownSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>, ecs::Resources<Network>> {
public:
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Shutdown; }
    void execute(float dt, Accessor sys, ecs::Command& command) override;
};

}
