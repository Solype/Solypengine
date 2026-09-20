#include "BulletCleanupSystem.hpp"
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

void BulletCleanupSystem::execute(float, Accessor sys_con, ecs::Command &command)
{
    auto stats = sys_con.resource<bullethell::Stats>();
    if (stats.is_valid() && stats->game_over)
        return;

    for (auto [entity, bullet] : sys_con.query<bullethell::PlayerBullet>()) {
        auto &transform = sys_con.get<ecs::Transform>(entity);
        if (transform && out_of_bounds(transform->get_local_position()))
            command.delete_entity(entity);
    }

    for (auto [entity, bullet] : sys_con.query<bullethell::EnemyBullet>()) {
        auto &transform = sys_con.get<ecs::Transform>(entity);
        if (transform && out_of_bounds(transform->get_local_position()))
            command.delete_entity(entity);
    }
}
