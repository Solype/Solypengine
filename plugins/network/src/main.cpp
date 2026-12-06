#include "ecs/EngineState.hpp"
#include "game/PluginInterface.hpp"
#include "net/Network.hpp"
#include "net/NetworkSystems.hpp"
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

    if (auto queue = sys.event<PeerEvent>(); queue.is_valid())
        queue->replace(std::move(events));
    if (auto queue = sys.event<Message>(); queue.is_valid())
        queue->replace(std::move(messages));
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

        reg.register_event<net::PeerEvent>();
        reg.register_event<net::Message>();
        reg.systems().add_system(std::make_unique<net::NetworkReceiveSystem>());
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
