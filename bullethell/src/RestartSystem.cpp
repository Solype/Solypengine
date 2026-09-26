#include "RestartSystem.hpp"
#include "ecs/Command.hpp"
#include "graphics/Color.hpp"

RestartSystem::RestartSystem(ecs::entity player)
    : _player(player)
{
}

void RestartSystem::execute(float, Accessor sys_con, ecs::Command &command)
{
    auto stats = sys_con.resource<bullethell::Stats>();
    if (!stats.is_valid() || !stats->game_over)
        return;

    auto input = sys_con.resource<input::ButtonInput<input::KeyCode>>();
    if (!input.is_valid() || !input->just_pressed(input::KeyCode::Enter))
        return;

    for (auto [entity, enemy] : sys_con.query<bullethell::Enemy>())
        command.delete_entity(entity);
    for (auto [entity, bullet] : sys_con.query<bullethell::PlayerBullet>())
        command.delete_entity(entity);
    for (auto [entity, bullet] : sys_con.query<bullethell::EnemyBullet>())
        command.delete_entity(entity);

    auto &player_transform = sys_con.get<ecs::Transform>(_player);
    if (player_transform)
        player_transform->set_local_position({0.0f, 250.0f, 0.0f});

    auto &player_cuboid = sys_con.get<components3d::Cuboid>(_player);
    if (player_cuboid)
        player_cuboid->color = renderer::Color::from_rgba8(0, 255, 255);

    stats->survived_time = 0.0f;
    stats->kills = 0;
    stats->game_over = false;
}
