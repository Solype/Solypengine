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
    double const now = clock_seconds();
    network->update(now);
    if (network->is_client()) {
        // Every tick, when a frame has several.
        auto state = sys.resource<ecs::EngineState>();
        for (auto [entity, avatar, buffer, input] : sys.query<LocalAvatar, InputBuffer, input::PlayerInput>()) {
            input::PlayerInput sampled = input;
            sampled.tick = state.is_valid() ? state->tick : input.tick;
            buffer.sample(sampled);
        }
    }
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
            replication->receive_snapshot(message.data, now);
        } else if (kind == kSnapshotAckMessage && server && replication.is_valid()) {
            std::uint32_t tick = 0;
            if (read_snapshot_ack(message.data, tick))
                replication->acknowledge(message.client, tick);
        } else if (kind == kInputsMessage && server) {
            std::vector<input::PlayerInput> received;
            if (read_inputs(message.data, received))
                for (auto [entity, owner, buffer] : sys.query<Owner, InputBuffer>())
                    if (owner.client == message.client && owner.client != 0)
                        buffer.receive(received);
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
    if (server)
        for (auto [entity, owner, buffer, player_input] : sys.query<Owner, InputBuffer, input::PlayerInput>()) {
            if (owner.client == 0)
                continue;
            if (auto const next = buffer.next()) {
                player_input.buttons = next->buttons;
                player_input.axes = next->axes;
                player_input.tick = next->tick;
            }
        }
    for (auto const& event : events) {
        if (event.kind != PeerEvent::Kind::Connected)
            _last_input_tick.erase(event.client);
        // A client that comes or goes starts from nothing: its next
        // snapshot is whole.
        if (server && replication.is_valid())
            replication->forget(event.client);
    }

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
    double tick_seconds = 1.0 / 60.0;
    if (auto state = sys.resource<ecs::EngineState>(); state.is_valid()) {
        tick = state->tick;
        if (state->fixed_delta_time > 0.0f)
            tick_seconds = state->fixed_delta_time;
    }
    bool const new_tick = tick != _last_tick;
    _last_tick = tick;

    if (network->is_server()) {
        Server* server = network->server();
        if (!new_tick || !server || network->summary().peers == 0)
            return;
        // Each client gets what changed since the last tick it confirmed.
        replication->capture(_reg, static_cast<std::uint32_t>(tick));
        for (ClientId id : server->clients())
            for (auto const& message : replication->snapshot_for(id))
                network->send_to(id, Channel::Unreliable, message);
        return;
    }

    Client* client = network->client();
    if (!client || client->state() != Client::State::Connected)
        return;
    // Every frame: the playback moves on between ticks too.
    double const delay = network->interpolation();
    bool const applied = delay == 0.0
        ? replication->apply(_reg, client->id())
        : replication->present(_reg, client->id(), clock_seconds(), tick_seconds, delay);
    if (applied && !_logged_first_snapshot) {
        _logged_first_snapshot = true;
        std::printf("network: first snapshot applied (tick %u, %zu entities)\n",
            replication->applied_tick(), replication->entity_count());
        std::fflush(stdout);
    }
    if (!new_tick)
        return;
    auto& avatars = _reg.get_components<LocalAvatar>();
    auto& inputs = _reg.get_components<input::PlayerInput>();
    for (auto index : avatars.used_indices()) {
        if (!inputs.contains(index))
            continue;
        auto& buffers = _reg.get_components<InputBuffer>();
        if (buffers.contains(index)) {
            if (!buffers[index]->inputs.empty())
                network->send(Channel::Unreliable, write_inputs(buffers[index]->inputs));
        } else {
            network->send(Channel::Unreliable, write_input(*inputs[index], static_cast<std::uint32_t>(tick)));
        }
        break;
    }
    // Every tick, though it may not have changed: a lost ack is covered by
    // the next one.
    if (replication->received_tick() != 0)
        network->send(Channel::Unreliable, write_snapshot_ack(replication->received_tick()));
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
        reg.register_component<net::InputBuffer>();
        reg.describe_component<net::Replicated>().read_only("id", &net::Replicated::id);
        reg.describe_component<net::Owner>().read_only("client", &net::Owner::client);
        reg.describe_component<net::LocalAvatar>();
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
