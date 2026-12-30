#include "ecs/BaseSystem.hpp"
#include "ecs/EngineState.hpp"
#include "game/PluginInterface.hpp"
#include "net/Network.hpp"
#include "steam/Api.hpp"
#include <algorithm>
#include <cstdio>
#include <exception>
#include <memory>
#include <string>
#include <vector>

namespace {

// What a friend's game is given to join: the same as on the command line, where
// Steam puts it when the game wasn't running.
constexpr std::string_view kConnect = "--connect=";

class SteamSystem : public ecs::BaseSystem<ecs::Components<ecs::RdComp<>, ecs::RWComp<>>, ecs::Resources<net::Network>> {
public:
    explicit SteamSystem(std::shared_ptr<steam::Api> api) : _api(std::move(api)) {}
    ecs::SystemCategory get_category() const override { return ecs::SystemCategory::Input; }

    void execute(float, Accessor sys, ecs::Command&) override
    {
        std::string const asked = _api->update();
        auto network = sys.resource<net::Network>();
        if (!network.is_valid())
            return;
        // Only another account: a friend's game must not send this one elsewhere.
        if (asked.starts_with(kConnect) && steam::account_of(asked.substr(kConnect.size())) != 0)
            network->ask_to_join(asked.substr(kConnect.size()));

        std::string status, join;
        if (network->mode() != net::Mode::Offline) {
            net::NetworkSummary const summary = network->summary();
            std::string const server = network->is_server() ? _api->address() : summary.address;
            status = network->is_server() ? "Hosting a game" : "In a game";
            // The friends of those who joined can join too.
            if (steam::account_of(server) != 0 && summary.state != "disconnected")
                join = std::string(kConnect) + server;
        }
        _api->show(status, join);
    }

private:
    std::shared_ptr<steam::Api> _api;
};

//   --no-steam              as if Steam wasn't there
//   --steam-library=PATH    this library rather than the one next to the engine
struct SteamPlugin : PluginInterface {
    SteamPlugin() { dependencies = { "network" }; }
    ~SteamPlugin() override { net::set_carrier("steam", {}); }

    void on_init(ecs::registry& reg) override
    {
        std::vector<std::string> args;
        if (auto state = reg.resource<ecs::EngineState>(); state.is_valid())
            args = state->arguments;
        if (std::ranges::find(args, "--no-steam") != args.end())
            return;
        std::string path;
        constexpr std::string_view kLibrary = "--steam-library=";
        for (std::string const& arg : args)
            if (arg.starts_with(kLibrary))
                path = arg.substr(kLibrary.size());

        std::string error;
        std::shared_ptr<steam::Api> const api = steam::Api::open(path, error);
        if (!api) {
            if (!error.empty())
                std::fprintf(stderr, "steam: %s, going on without it\n", error.c_str());
            return;
        }
        std::printf("steam: %s, reached at %s\n", api->name().c_str(), api->address().c_str());
        std::fflush(stdout);
        net::set_carrier("steam", [api](bool serving) { return api->open_transport(serving); });
        reg.systems().add_system(std::make_unique<SteamSystem>(api));

        // The network plugin started without this carrier.
        net::Options const options = net::parse_options(args);
        auto network = reg.resource<net::Network>();
        if (network.is_valid() && (options.mode == net::Mode::Server || !net::carrier_of(options.server).empty())) {
            try {
                network->restart(options, net::clock_seconds());
                if (options.mode == net::Mode::Client)
                    std::printf("steam: connecting to %s\n", options.server.c_str());
            } catch (std::exception const& failure) {
                std::fprintf(stderr, "steam: %s, staying offline\n", failure.what());
            }
        }
    }
};

}

extern "C"
std::unique_ptr<PluginInterface> starter()
{
    return std::make_unique<SteamPlugin>();
}
