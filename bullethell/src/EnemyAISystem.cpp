#include "EnemyAISystem.hpp"
#include "Bullet.hpp"
#include "ecs/Command.hpp"
#include "game/GlobalTransform.hpp"
#include "graphics/Color.hpp"
#include "graphics/components2d.hpp"
#include "physics/Collider2D.hpp"
#include "physics/Velocity.hpp"
#include <cmath>
#include <glm/glm.hpp>

namespace {
constexpr float kMoveSpeed = 45.0f;
constexpr float kShootInterval = 1.4f;
constexpr float kBulletSpeed = 150.0f;
// Distance past which an enemy is considered lost rather than pursuing —
// generous margin beyond the visible arena, same idea as bullets'
// out-of-bounds cleanup.
constexpr float kBound = 700.0f;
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
        auto &velocity = sys_con.get<physics::Velocity>(entity);
        if (!transform || !velocity)
            continue;

        Vec3 pos = transform->get_local_position();

        glm::vec2 to_player{ player_pos.x - pos.x, player_pos.y - pos.y };
        float len = glm::length(to_player);
        glm::vec2 direction = len > 0.0001f ? to_player / len : glm::vec2{0.0f, 1.0f};

        velocity->set(direction, kMoveSpeed);

        if (std::abs(pos.x) > kBound || std::abs(pos.y) > kBound) {
            command.delete_entity(entity);
            continue;
        }

        enemy.shoot_timer += dt;
        if (enemy.shoot_timer < kShootInterval)
            continue;
        enemy.shoot_timer = 0.0f;

        ecs::Transform bullet_transform;
        bullet_transform.set_local_position(pos);

        physics::Velocity bullet_velocity;
        bullet_velocity.set(direction, kBulletSpeed);

        command.create_entity(
            ecs::GlobalTransform{},
            bullet_transform,
            bullethell::EnemyBullet{},
            bullet_velocity,
            components2d::Circle{ 4.0f, renderer::Color::Red },
            physics::Collider2D{ glm::vec2{4.0f, 4.0f} }
        );
    }
}
