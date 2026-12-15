#include "GameFlowSystem.hpp"
#include "Controls.hpp"
#include "ecs/Command.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>
#include <optional>
#include <string>

GameFlowSystem::GameFlowSystem(ecs::entity player, bool client)
    : _player(player)
    , _client(client)
{
}

void GameFlowSystem::reset_run(Accessor &sys_con, ecs::Command &command)
{
    if (_client) {
        if (auto &player_input = sys_con.get<input::PlayerInput>(_player)) {
            player_input->axes[bullethell::controls::kYawAxis] = bullethell::controls::kStartYaw;
            player_input->axes[bullethell::controls::kPitchAxis] = bullethell::controls::kStartPitch;
        }
        return;
    }

    for (auto [entity, enemy] : sys_con.query<bullethell::Enemy>())
        command.delete_entity(entity);
    for (auto [entity, bullet] : sys_con.query<bullethell::PlayerBullet>())
        command.delete_entity(entity);
    for (auto [entity, bullet] : sys_con.query<bullethell::EnemyBullet>())
        command.delete_entity(entity);

    // Facing the start yaw: no rotation (see PlayerControlSystem's
    // yaw-to-rotation mapping).
    if (auto &transform = sys_con.get<ecs::Transform>(_player)) {
        transform->set_local_position({ 0.0f, 0.0f, 0.0f });
        transform->set_local_rotation(Quat{ 1.0f, 0.0f, 0.0f, 0.0f });
    }
    if (auto &player_input = sys_con.get<input::PlayerInput>(_player)) {
        player_input->axes[bullethell::controls::kYawAxis] = bullethell::controls::kStartYaw;
        player_input->axes[bullethell::controls::kPitchAxis] = bullethell::controls::kStartPitch;
    }
    if (auto &body = sys_con.get<physics::RigidBody3D>(_player))
        body->linear_velocity = glm::vec3{0.0f};

    auto scene = sys_con.resource<ecs::Scene>();
    for (auto [entity, prop, object] : sys_con.query<bullethell::Prop, ecs::SceneObject>()) {
        auto &transform = sys_con.get<ecs::Transform>(entity);
        auto &body = sys_con.get<physics::RigidBody3D>(entity);
        if (!transform || !body)
            continue;
        auto const start = scene.is_valid() ? scene->start_transform(object) : std::nullopt;
        if (!start)
            continue;
        *transform = *start;
        body->linear_velocity = glm::vec3{0.0f};
        body->angular_velocity = glm::vec3{0.0f};
        // Awake: what was placed in the air falls, the rest settles and
        // goes to sleep by itself.
        body->wake_up();
    }

    if (auto &health = sys_con.get<bullethell::Health>(_player)) {
        health->current = health->max;
        health->invulnerable_timer = 0.0f;
    }

    auto stats = sys_con.resource<bullethell::Stats>();
    if (stats.is_valid()) {
        stats->survived_time = 0.0f;
        stats->kills = 0;
    }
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

void GameFlowSystem::activate(Accessor &sys_con, ecs::Command &command, bullethell::MenuAction action)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    switch (action) {
        case bullethell::MenuAction::Play:
        case bullethell::MenuAction::Restart:
            reset_run(sys_con, command);
            flow->phase = bullethell::Phase::Playing;
            break;
        case bullethell::MenuAction::Resume:
            flow->phase = bullethell::Phase::Playing;
            break;
        case bullethell::MenuAction::MainMenu:
            // Cleared so the menu's backdrop is an empty arena, not a
            // frozen swarm.
            reset_run(sys_con, command);
            flow->phase = bullethell::Phase::Menu;
            flow->selected = 0;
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
            flow->selected = 2;
            break;
        case bullethell::MenuAction::Leave:
            if (auto network = sys_con.resource<net::Network>(); network.is_valid())
                network->set_status("");
            restart_network(sys_con, net::Mode::Offline, {});
            break;
    }
}

void GameFlowSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    // A client whose server is gone (or never answered, or refused it):
    // back offline, the reason on the main menu.
    if (_client) {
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
    // Play, in the editor: the arena at once, not the main menu.
    if (auto state = sys_con.resource<ecs::EngineState>(); state.is_valid() && state->start_level) {
        state->start_level = false;
        if (flow->phase == bullethell::Phase::Menu)
            activate(sys_con, command, bullethell::MenuAction::Play);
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
        activate(sys_con, command, bullethell::MenuAction::Back);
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
                activate(sys_con, command, entries[clicked].action);
            else if (keys->just_pressed(input::KeyCode::Enter) || keys->just_pressed(input::KeyCode::KpEnter))
                activate(sys_con, command, entries[selected].action);
        }
    }

    bool const playing = flow->phase == bullethell::Phase::Playing;

    if (auto state = sys_con.resource<ecs::EngineState>(); state.is_valid())
        state->time_scale = playing || flow->online ? 1.0f : 0.0f;

    if (auto &bindings = sys_con.get<input::InputBindings>(_player))
        bindings->enabled = playing;

    if (auto window = sys_con.resource<renderer::WindowInfo>(); window.is_valid())
        window->cursor_mode = playing
            ? renderer::WindowInfo::CursorMode::Locked
            : renderer::WindowInfo::CursorMode::Visible;
}

void MenuPointerSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!flow.is_valid())
        return;
    bullethell::Phase const phase = flow->phase;

    bool moved = false;
    if (auto cursor = sys_con.event<input::CursorMovedEvent>(); cursor.is_valid()) {
        for (auto const& event : cursor->read()) {
            _cursor_x = event.x;
            _cursor_y = event.y;
            moved = true;
        }
    }
    bool clicking = false;
    if (auto buttons = sys_con.event<input::MouseButtonEvent>(); buttons.is_valid())
        for (auto const& event : buttons->read())
            if (event.pressed && event.button == input::MouseButton::Left)
                clicking = true;

    // Typing the address: printable ASCII only (a host name or an IP and
    // a port), and not too long to show.
    if (phase == bullethell::Phase::Join) {
        std::string address = flow->address;
        if (auto text = sys_con.event<input::TextEvent>(); text.is_valid())
            for (auto const& event : text->read())
                if (event.codepoint > 32 && event.codepoint < 127 && address.size() < 64)
                    address.push_back(static_cast<char>(event.codepoint));
        if (auto keys = sys_con.event<input::KeyEvent>(); keys.is_valid())
            for (auto const& event : keys->read())
                if (event.pressed && event.key == input::KeyCode::Backspace && !address.empty())
                    address.pop_back();
        flow->address = address;
    }

    if (phase == bullethell::Phase::Playing || _cursor_x < 0.0f)
        return;
    auto window = sys_con.resource<renderer::WindowInfo>();
    if (!window.is_valid())
        return;
    float const width = static_cast<float>(window->width);
    float const height = static_cast<float>(window->height);

    // Wide enough for the longest label, centered as HudSystem draws them.
    constexpr float kHalfWidth = 260.0f;
    constexpr float kMargin = 10.0f;
    std::size_t const count = bullethell::menu_entries(phase, flow->online).size();
    for (std::size_t i = 0; i < count; ++i) {
        float const top = bullethell::menu_entry_top(i, height);
        bool const over = std::abs(_cursor_x - width * 0.5f) <= kHalfWidth
            && _cursor_y >= top - kMargin && _cursor_y <= top + bullethell::kMenuEntryHeight + kMargin;
        if (!over)
            continue;
        // Only when the mouse moves: the keyboard keeps its selection
        // under a still cursor.
        if (moved)
            flow->selected = static_cast<int>(i);
        if (clicking)
            flow->clicked = static_cast<int>(i);
        break;
    }
}
