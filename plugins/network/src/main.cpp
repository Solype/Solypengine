#include "ecs/EngineState.hpp"
#include "game/PluginInterface.hpp"
#include "net/Network.hpp"
#include "net/NetworkSystems.hpp"
#include "net/Replication.hpp"
#include <cstdio>
#include <exception>
#include <memory>

namespace net {

void NetworkReceiveSystem::execute(float, Accessor sys, ecs::Command&)
{
    auto network = sys.resource<Network>();
    if (!network.is_valid() || network->mode() == Mode::Offline)
        return;
    network->update(clock_seconds());
    auto events = network->take_events();
    auto messages = network->take_messages();

    for (auto const& event : events) {
        char const* side = network->is_server() ? "client" : "server";
        switch (event.kind) {
        case PeerEvent::Kind::Connected:
            if (network->is_server())
                std::printf("network: client %u connected\n", unsigned(event.client));
            else
                std::printf("network: connected to the server as client %u\n", unsigned(event.client));
            break;
        case PeerEvent::Kind::Disconnected:
            std::printf("network: %s %u disconnected (%s)\n", side, unsigned(event.client), to_string(event.reason));
            break;
        case PeerEvent::Kind::Rejected:
            std::printf("network: the server refused us (%s)\n", to_string(event.reason));
            break;
        }
    }
    if (!events.empty())
        std::fflush(stdout);

    // Engine messages are ours; the rest is the game's.
    bool const server = network->is_server();
    auto replication = sys.resource<Replication>();
    std::vector<Message> game_messages;
    std::unordered_map<ClientId, std::pair<std::uint32_t, input::PlayerInput>> inputs;
    for (auto& message : messages) {
        std::uint8_t const kind = message.data.empty() ? 0 : message.data.front();
        if (kind >= kFirstGameMessage) {
            game_messages.push_back(std::move(message));
        } else if (kind == kSnapshotMessage && !server && replication.is_valid()) {
            replication->receive_snapshot(message.data);
        } else if (kind == kInputMessage && server) {
            input::PlayerInput input;
            std::uint32_t tick = 0;
            if (!read_input(message.data, input, tick))
                continue;
            auto last = _last_input_tick.find(message.client);
            if (last != _last_input_tick.end() && tick <= last->second)
                continue; // older than one already applied (reordered)
            _last_input_tick[message.client] = tick;
            inputs[message.client] = { tick, input };
        }
    }
    if (!inputs.empty()) {
        for (auto [entity, owner, player_input] : sys.query<Owner, input::PlayerInput>()) {
            auto it = inputs.find(owner.client);
            if (owner.client == 0 || it == inputs.end())
                continue;
            player_input.buttons = it->second.second.buttons;
            player_input.axes = it->second.second.axes;
            player_input.tick = it->second.first;
        }
    }
    for (auto const& event : events)
        if (event.kind != PeerEvent::Kind::Connected)
            _last_input_tick.erase(event.client);

    if (auto queue = sys.event<PeerEvent>(); queue.is_valid())
        queue->replace(std::move(events));
    if (auto queue = sys.event<Message>(); queue.is_valid())
        queue->replace(std::move(game_messages));
}

void ReplicationSystem::execute(float, Accessor sys, ecs::Command&)
{
    auto network = sys.resource<Network>();
    auto replication = sys.resource<Replication>();
    if (!network.is_valid() || !replication.is_valid() || network->mode() == Mode::Offline)
        return;
    std::uint64_t tick = 0;
    if (auto state = sys.resource<ecs::EngineState>(); state.is_valid())
        tick = state->tick;
    if (tick == _last_tick)
        return;
    _last_tick = tick;

    if (network->is_server()) {
        if (network->summary().peers == 0)
            return;
        for (auto const& message : replication->write_snapshot(_reg, static_cast<std::uint32_t>(tick)))
            network->send(Channel::Unreliable, message);
        return;
    }

    Client* client = network->client();
    if (!client || client->state() != Client::State::Connected)
        return;
    if (replication->apply(_reg, client->id()) && !_logged_first_snapshot) {
        _logged_first_snapshot = true;
        std::printf("network: first snapshot applied (tick %u, %zu entities)\n",
            replication->applied_tick(), replication->entity_count());
        std::fflush(stdout);
    }
    auto& avatars = _reg.get_components<LocalAvatar>();
    auto& inputs = _reg.get_components<input::PlayerInput>();
    for (auto index : avatars.used_indices()) {
        if (!inputs.contains(index))
            continue;
        network->send(Channel::Unreliable, write_input(*inputs[index], static_cast<std::uint32_t>(tick)));
        break;
    }
}

void NetworkSendSystem::execute(float, Accessor sys, ecs::Command&)
{
    if (auto network = sys.resource<Network>(); network.is_valid())
        network->flush(clock_seconds());
}

void NetworkShutdownSystem::execute(float, Accessor sys, ecs::Command&)
{
    if (auto network = sys.resource<Network>(); network.is_valid())
        network->shutdown();
}

}

namespace {

// UDP transport and sessions (see net/Network.hpp): reads --server /
// --connect from the command line, registers the net::Network resource,
// the net::PeerEvent and net::Message events, and the systems driving
// them. Without those options it stays offline: no socket at all.
struct NetworkPlugin : PluginInterface {
    void on_init(ecs::registry& reg) override
    {
        std::vector<std::string> args;
        if (auto state = reg.resource<ecs::EngineState>(); state.is_valid())
            args = state->arguments;

        net::Options const options = net::parse_options(args);
        if (!options.error.empty())
            std::fprintf(stderr, "network: %s, staying offline\n", options.error.c_str());

        try {
            reg.emplace_resource<net::Network>(options, net::clock_seconds());
        } catch (std::exception const& error) {
            std::fprintf(stderr, "network: %s, staying offline\n", error.what());
            reg.emplace_resource<net::Network>();
        }

        auto summary = reg.resource<net::Network>()->summary();
        if (summary.mode == net::Mode::Server)
            std::printf("network: server listening on UDP %s (up to %zu clients)\n",
                summary.address.c_str(), options.max_clients);
        else if (summary.mode == net::Mode::Client)
            std::printf("network: connecting to %s\n", summary.address.c_str());
        if (summary.mode != net::Mode::Offline && options.conditions.active())
            std::printf("network: simulating %.0f ms latency, +/-%.0f ms jitter, %.0f%% loss each way\n",
                options.conditions.latency * 1000.0, options.conditions.jitter * 1000.0,
                options.conditions.loss * 100.0);

        reg.register_component<net::Replicated>();
        reg.register_component<net::Owner>();
        reg.register_component<net::LocalAvatar>();
        reg.register_event<net::PeerEvent>();
        reg.register_event<net::Message>();
        reg.systems().add_system(std::make_unique<net::NetworkReceiveSystem>());
        reg.systems().add_system(std::make_unique<net::ReplicationSystem>(reg));
        reg.systems().add_system(std::make_unique<net::NetworkSendSystem>());
        reg.systems().add_system(std::make_unique<net::NetworkShutdownSystem>());
    }
};

}

extern "C"
std::unique_ptr<PluginInterface> starter()
{
    return std::make_unique<NetworkPlugin>();
}
