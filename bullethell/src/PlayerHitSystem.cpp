#include "PlayerHitSystem.hpp"
#include "ecs/Command.hpp"
#include "graphics/Color.hpp"

PlayerHitSystem::PlayerHitSystem(ecs::entity player)
    : _player(player)
{
}

void PlayerHitSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto events = sys_con.event<physics::CollisionEvent>();
    auto stats = sys_con.resource<bullethell::Stats>();
    if (!events.is_valid() || !stats.is_valid() || stats->game_over)
        return;

    for (auto const& hit : events->read()) {
        if (hit.entity_a != _player && hit.entity_b != _player)
            continue;

        ecs::entity other = (hit.entity_a == _player) ? hit.entity_b : hit.entity_a;

        auto &enemy = sys_con.get<bullethell::Enemy>(other);
        auto &enemy_bullet = sys_con.get<bullethell::EnemyBullet>(other);
        if (!enemy && !enemy_bullet)
            continue;

        stats->game_over = true;
        auto &player_cuboid = sys_con.get<components3d::Cuboid>(_player);
        if (player_cuboid)
            player_cuboid->color = renderer::Color::from_rgba8(90, 90, 90);

        for (auto [moving_entity, velocity] : sys_con.query<physics::Velocity>())
            velocity.set(glm::vec2{0.0f, 0.0f}, 0.0f);
        break;
    }
}
