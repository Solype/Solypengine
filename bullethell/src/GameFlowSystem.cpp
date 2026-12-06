#include "GameFlowSystem.hpp"
#include "Controls.hpp"
#include "ecs/Command.hpp"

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

    for (auto [entity, prop] : sys_con.query<bullethell::Prop>()) {
        auto &transform = sys_con.get<ecs::Transform>(entity);
        auto &body = sys_con.get<physics::RigidBody3D>(entity);
        if (!transform || !body)
            continue;
        transform->set_local_position(prop.home_position);
        transform->set_local_rotation(Quat{ 1.0f, 0.0f, 0.0f, 0.0f });
        body->linear_velocity = glm::vec3{0.0f};
        body->angular_velocity = glm::vec3{0.0f};
        // Settled where it was placed: no need to simulate it until
        // something touches it.
        body->asleep = true;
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

void GameFlowSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    auto keys = sys_con.resource<input::ButtonInput<input::KeyCode>>();
    if (!flow.is_valid() || !keys.is_valid())
        return;

    bullethell::Phase phase = flow->phase;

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
    } else {
        auto const entries = bullethell::menu_entries(phase);
        int const count = static_cast<int>(entries.size());

        if (count > 0) {
            int selected = flow->selected;
            if (keys->just_pressed(input::KeyCode::Z) || keys->just_pressed(input::KeyCode::Up))
                selected = (selected - 1 + count) % count;
            if (keys->just_pressed(input::KeyCode::S) || keys->just_pressed(input::KeyCode::Down))
                selected = (selected + 1) % count;
            flow->selected = selected;

            if (keys->just_pressed(input::KeyCode::Enter)) {
                switch (entries[selected].action) {
                    case bullethell::MenuAction::Play:
                    case bullethell::MenuAction::Restart:
                        reset_run(sys_con, command);
                        flow->phase = bullethell::Phase::Playing;
                        break;
                    case bullethell::MenuAction::Resume:
                        flow->phase = bullethell::Phase::Playing;
                        break;
                    case bullethell::MenuAction::MainMenu:
                        // Cleared so the menu's backdrop is an empty arena,
                        // not a frozen swarm.
                        reset_run(sys_con, command);
                        flow->phase = bullethell::Phase::Menu;
                        flow->selected = 0;
                        break;
                    case bullethell::MenuAction::Quit:
                        if (auto state = sys_con.resource<ecs::EngineState>(); state.is_valid())
                            state->should_stop = true;
                        break;
                }
            }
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
