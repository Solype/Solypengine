#include "EnemyAISystem.hpp"
#include "Bullet.hpp"
#include "ecs/Command.hpp"
#include "game/GlobalTransform.hpp"
#include "graphics/Color.hpp"
#include "graphics/components2d.hpp"
#include "physics/Collider2D.hpp"
#include <glm/glm.hpp>

namespace {
constexpr float kDriftSpeed = 25.0f;
constexpr float kShootInterval = 1.4f;
constexpr float kBulletSpeed = 150.0f;
constexpr float kDespawnY = 400.0f;
}

EnemyAISystem::EnemyAISystem(ecs::entity player)
    : _player(player)
{
}

void EnemyAISystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto stats = sys_con.resource<bullethell::Stats>();
    if (stats.is_valid() && stats->game_over)
        return;

    auto &player_transform = sys_con.get<ecs::Transform>(_player);
    if (!player_transform)
        return;

    Vec3 player_pos = player_transform->get_local_position();

    for (auto [entity, enemy] : sys_con.query<bullethell::Enemy>()) {
        auto &transform = sys_con.get<ecs::Transform>(entity);
        if (!transform)
            continue;

        Vec3 pos = transform->get_local_position();
        pos.y += kDriftSpeed * dt;
        transform->set_local_position(pos);

        if (pos.y > kDespawnY) {
            command.delete_entity(entity);
            continue;
        }

        enemy.shoot_timer += dt;
        if (enemy.shoot_timer < kShootInterval)
            continue;
        enemy.shoot_timer = 0.0f;

        glm::vec2 to_player{ player_pos.x - pos.x, player_pos.y - pos.y };
        float len = glm::length(to_player);
        glm::vec2 direction = len > 0.0001f ? to_player / len : glm::vec2{0.0f, 1.0f};

        ecs::Transform bullet_transform;
        bullet_transform.set_local_position(pos);

        command.create_entity(
            ecs::GlobalTransform{},
            bullet_transform,
            bullethell::EnemyBullet{ direction * kBulletSpeed },
            components2d::Circle{ 4.0f, renderer::Color::Red },
            physics::Collider2D{ glm::vec2{4.0f, 4.0f} }
        );
    }
}
