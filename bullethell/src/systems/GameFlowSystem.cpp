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

void GameFlowSystem::activate(Accessor &sys_con, bullethell::MenuAction action)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    switch (action) {
        case bullethell::MenuAction::Play:
        case bullethell::MenuAction::Restart:
            go(sys_con, flow->level, bullethell::Phase::Playing);
            break;
        case bullethell::MenuAction::Level:
            // The next one.
            if (auto scenes = sys_con.resource<scenes::Scenes>(); scenes.is_valid()) {
                std::vector<std::string> levels = scenes->names();
                std::erase(levels, bullethell::kMenuScene);
                auto const next = std::ranges::upper_bound(levels, flow->level);
                if (!levels.empty())
                    flow->level = next == levels.end() ? levels.front() : *next;
            }
            break;
        case bullethell::MenuAction::Resume:
            flow->phase = bullethell::Phase::Playing;
            break;
        case bullethell::MenuAction::MainMenu:
            go(sys_con, bullethell::kMenuScene, bullethell::Phase::Menu);
            break;
        case bullethell::MenuAction::Quit:
            if (auto state = sys_con.resource<ecs::EngineState>(); state.is_valid())
                state->should_stop = true;
            break;
        case bullethell::MenuAction::Host:
            restart_network(sys_con, net::Mode::Server, {});
            break;
        case bullethell::MenuAction::Join:
            flow->phase = bullethell::Phase::Join;
            flow->selected = 0;
            break;
        case bullethell::MenuAction::Connect: {
            std::string const address = flow->address;
            if (address.empty()) {
                if (auto network = sys_con.resource<net::Network>(); network.is_valid())
                    network->set_status("Tapez l'adresse du serveur");
                break;
            }
            restart_network(sys_con, net::Mode::Client, address);
            break;
        }
        case bullethell::MenuAction::Back:
            flow->phase = bullethell::Phase::Menu;
            flow->selected = 3;
            break;
        case bullethell::MenuAction::Leave:
            if (auto network = sys_con.resource<net::Network>(); network.is_valid())
                network->set_status("");
            restart_network(sys_con, net::Mode::Offline, {});
            break;
    }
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
    // menu, unless that's what is being edited.
    if (auto state = sys_con.resource<ecs::EngineState>(); state.is_valid() && state->start_level) {
        state->start_level = false;
        if (flow->phase == bullethell::Phase::Menu && world->scene != bullethell::kMenuScene && !world->scene.empty()) {
            flow->level = world->scene;
            activate(sys_con, bullethell::MenuAction::Play);
        }
    }
#endif

    bullethell::Phase const phase = flow->phase;
    bool const online = flow->online;
    int const clicked = flow->clicked;
    flow->clicked = -1;

    if (phase == bullethell::Phase::Playing) {
        auto stats = sys_con.resource<bullethell::Stats>();
        if (stats.is_valid())
            stats->survived_time += dt;

        if (keys->just_pressed(input::KeyCode::Escape)) {
            flow->phase = bullethell::Phase::Paused;
            flow->selected = 0;
        }
    } else if (phase == bullethell::Phase::Paused && keys->just_pressed(input::KeyCode::Escape)) {
        flow->phase = bullethell::Phase::Playing;
    } else if (phase == bullethell::Phase::Join && keys->just_pressed(input::KeyCode::Escape)) {
        activate(sys_con, bullethell::MenuAction::Back);
    } else {
        auto const entries = bullethell::menu_entries(phase, online);
        int const count = static_cast<int>(entries.size());

        if (count > 0) {
            // On the Join screen letters are typed into the address: only
            // the arrows move.
            bool const typing = phase == bullethell::Phase::Join;
            int selected = std::clamp(flow->selected, 0, count - 1);
            if ((!typing && keys->just_pressed(input::KeyCode::Z)) || keys->just_pressed(input::KeyCode::Up))
                selected = (selected - 1 + count) % count;
            if ((!typing && keys->just_pressed(input::KeyCode::S)) || keys->just_pressed(input::KeyCode::Down))
                selected = (selected + 1) % count;
            flow->selected = selected;

            if (clicked >= 0 && clicked < count)
                activate(sys_con, entries[clicked].action);
            else if (keys->just_pressed(input::KeyCode::Enter) || keys->just_pressed(input::KeyCode::KpEnter))
                activate(sys_con, entries[selected].action);
        }
    }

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
