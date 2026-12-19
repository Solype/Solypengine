#include "GameFlowSystem.hpp"
#include "CameraFollowSystem.hpp"
#include "ecs/Command.hpp"
#include <algorithm>
#include <cstdio>
#include <exception>
#include <string>
#include <vector>

void GameFlowSystem::setup(ecs::SystemSetup& setup)
{
    setup.after<CameraFollowSystem>();
}

void GameFlowSystem::go(Accessor &sys_con, std::string const& scene, bullethell::Phase phase)
{
    auto scenes = sys_con.resource<scenes::Scenes>();
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!scenes.is_valid() || !flow.is_valid())
        return;
    scenes->open(scene);
    flow->next_phase = phase;
}

bool GameFlowSystem::restart_network(Accessor &sys_con, net::Mode mode, std::string const& address)
{
    auto network = sys_con.resource<net::Network>();
    auto state = sys_con.resource<ecs::EngineState>();
    if (!network.is_valid() || !state.is_valid())
        return false;

    // From the launch options (a simulated bad network, a port, a client
    // limit still apply), in the role asked for.
    net::Options options = net::parse_options(state->arguments);
    options.mode = mode;
    if (mode == net::Mode::Client)
        options.server = address;
    try {
        network->restart(options, net::clock_seconds());
    } catch (std::exception const& error) {
        network->set_status(std::string("Impossible : ") + error.what());
        return false;
    }
    if (mode != net::Mode::Offline)
        network->set_status("");
    state->library_requests.push_back({ ecs::LibraryRequest::Action::ReloadGame });
    return true;
}

void GameFlowSystem::activate(Accessor &sys_con, std::string const& action)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    auto network = sys_con.resource<net::Network>();
    if (action == "play" || action == "restart") {
        go(sys_con, flow->level, bullethell::Phase::Playing);
    } else if (action == "level") {
        // The next one.
        if (auto scenes = sys_con.resource<scenes::Scenes>(); scenes.is_valid()) {
            std::vector<std::string> levels = scenes->names();
            std::erase_if(levels, [](std::string const& name) { return !bullethell::is_level(name); });
            auto const next = std::ranges::upper_bound(levels, flow->level);
            if (!levels.empty())
                flow->level = next == levels.end() ? levels.front() : *next;
        }
    } else if (action == "resume") {
        flow->phase = bullethell::Phase::Playing;
    } else if (action == "main_menu") {
        go(sys_con, bullethell::kMenuScene, bullethell::Phase::Menu);
    } else if (action == "quit") {
        if (auto state = sys_con.resource<ecs::EngineState>(); state.is_valid())
            state->should_stop = true;
    } else if (action == "host") {
        restart_network(sys_con, net::Mode::Server, {});
    } else if (action == "join") {
        flow->phase = bullethell::Phase::Join;
    } else if (action == "connect") {
        std::string address = sys_con.resource<ui::Values>()->text("address");
        std::erase(address, ' ');
        if (!address.empty())
            restart_network(sys_con, net::Mode::Client, address);
    } else if (action == "back") {
        flow->phase = bullethell::Phase::Menu;
    } else if (action == "leave") {
        if (network.is_valid())
            network->set_status("");
        restart_network(sys_con, net::Mode::Offline, {});
    } else {
        std::fprintf(stderr, "bullethell: no action \"%s\"\n", action.c_str());
    }
}

void GameFlowSystem::show_screens(Accessor &sys_con)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    auto scenes = sys_con.resource<scenes::Scenes>();
    auto state = sys_con.resource<ecs::EngineState>();
    if (!scenes.is_valid() || !state.is_valid() || state->headless)
        return;
#ifdef SOLYPENGINE_EDITOR_TOOLS
    if (state->editing)
        return;
#endif
    if (flow->next_phase) {
        // The next scene takes them all along. Unless it couldn't be opened:
        // nothing changes then.
        if (scenes->has_requests())
            return;
        flow->next_phase.reset();
    }

    std::vector<std::string> wanted;
    switch (flow->phase) {
        case bullethell::Phase::Menu: wanted = { "ui_menu" }; break;
        case bullethell::Phase::Join: wanted = { "ui_join" }; break;
        case bullethell::Phase::Paused: wanted = { flow->online ? "ui_pause_online" : "ui_pause" }; break;
        case bullethell::Phase::GameOver: wanted = { "ui_game_over" }; break;
        case bullethell::Phase::Playing: {
            // A client still reaching its server: the arena is empty.
            auto network = sys_con.resource<net::Network>();
            bool const connecting = network.is_valid() && network->mode() == net::Mode::Client
                && network->summary().state != "connected";
            wanted = { connecting ? "ui_connecting" : "ui_hud" };
            break;
        }
    }
    if (flow->debug)
        wanted.push_back("ui_debug");

    std::vector<std::string> const shown = flow->screens;
    for (std::string const& screen : shown)
        if (std::ranges::find(wanted, screen) == wanted.end())
            scenes->remove(screen);
    for (std::string const& screen : wanted)
        if (std::ranges::find(shown, screen) == shown.end())
            scenes->add(screen);
    flow->screens = wanted;
}

void GameFlowSystem::execute(float dt, Accessor sys_con, ecs::Command &)
{
    auto world = sys_con.resource<bullethell::World>();
    if (!world.is_valid())
        return;

    // A client whose server is gone (or never answered, or refused it):
    // back offline, the reason on the main menu.
    if (world->client) {
        if (auto events = sys_con.event<net::PeerEvent>(); events.is_valid()) {
            for (auto const& event : events->read()) {
                if (event.kind == net::PeerEvent::Kind::Connected)
                    continue;
                std::string reason = event.kind == net::PeerEvent::Kind::Rejected
                    ? "Le serveur a refusé la connexion"
                    : "Déconnecté du serveur";
                reason += std::string(" (") + net::to_string(event.reason) + ")";
                std::printf("bullethell: %s, back to the menu, offline\n", reason.c_str());
                std::fflush(stdout);
                if (auto network = sys_con.resource<net::Network>(); network.is_valid())
                    network->set_status(reason);
                restart_network(sys_con, net::Mode::Offline, {});
                return;
            }
        }
    }

    auto flow = sys_con.resource<bullethell::GameFlow>();
    auto keys = sys_con.resource<input::ButtonInput<input::KeyCode>>();
    if (!flow.is_valid() || !keys.is_valid())
        return;

#ifdef SOLYPENGINE_EDITOR_TOOLS
    // Play, in the editor: the level being edited at once, not the main
    // menu, unless that's what is being edited, or a screen.
    if (auto state = sys_con.resource<ecs::EngineState>(); state.is_valid() && state->start_level) {
        state->start_level = false;
        if (bullethell::is_level(world->scene)) {
            flow->level = world->scene;
            activate(sys_con, "play");
        } else {
            activate(sys_con, "main_menu");
        }
    }
#endif

    bullethell::Phase const phase = flow->phase;

    if (phase == bullethell::Phase::Playing) {
        auto stats = sys_con.resource<bullethell::Stats>();
        if (stats.is_valid())
            stats->survived_time += dt;

        if (keys->just_pressed(input::KeyCode::Escape))
            flow->phase = bullethell::Phase::Paused;
    } else if (phase == bullethell::Phase::Paused && keys->just_pressed(input::KeyCode::Escape)) {
        flow->phase = bullethell::Phase::Playing;
    } else if (phase == bullethell::Phase::Join && keys->just_pressed(input::KeyCode::Escape)) {
        activate(sys_con, "back");
    }

    if (auto clicks = sys_con.resource<ui::Clicks>(); clicks.is_valid())
        for (auto const& click : clicks->take())
            activate(sys_con, click.action);
    show_screens(sys_con);

    bool const playing = flow->phase == bullethell::Phase::Playing;

    if (auto state = sys_con.resource<ecs::EngineState>(); state.is_valid())
        state->time_scale = playing || flow->online || world->scene == bullethell::kMenuScene ? 1.0f : 0.0f;

    if (auto &bindings = sys_con.get<input::InputBindings>(world->player))
        bindings->enabled = playing;

    if (auto window = sys_con.resource<renderer::WindowInfo>(); window.is_valid())
        window->cursor_mode = playing
            ? renderer::WindowInfo::CursorMode::Locked
            : renderer::WindowInfo::CursorMode::Visible;
}
