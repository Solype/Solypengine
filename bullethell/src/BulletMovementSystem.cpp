#include "BulletMovementSystem.hpp"
#include "ecs/Command.hpp"
#include <cmath>

namespace {

constexpr float kBoundX = 700.0f;
constexpr float kBoundY = 450.0f;

bool out_of_bounds(Vec3 const& pos)
{
    return std::abs(pos.x) > kBoundX || std::abs(pos.y) > kBoundY;
}

}

void BulletMovementSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto stats = sys_con.resource<bullethell::Stats>();
    if (stats.is_valid() && stats->game_over)
        return;

    for (auto [entity, bullet] : sys_con.query<bullethell::PlayerBullet>()) {
        auto &transform = sys_con.get<ecs::Transform>(entity);
        if (!transform)
            continue;

        Vec3 pos = transform->get_local_position();
        pos.x += bullet.velocity.x * dt;
        pos.y += bullet.velocity.y * dt;

        if (out_of_bounds(pos)) {
            command.delete_entity(entity);
            continue;
        }
        transform->set_local_position(pos);
    }

    for (auto [entity, bullet] : sys_con.query<bullethell::EnemyBullet>()) {
        auto &transform = sys_con.get<ecs::Transform>(entity);
        if (!transform)
            continue;

        Vec3 pos = transform->get_local_position();
        pos.x += bullet.velocity.x * dt;
        pos.y += bullet.velocity.y * dt;

        if (out_of_bounds(pos)) {
            command.delete_entity(entity);
            continue;
        }
        transform->set_local_position(pos);
    }
}
