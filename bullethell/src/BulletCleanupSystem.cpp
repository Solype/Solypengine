#include "BulletCleanupSystem.hpp"
#include "ecs/Command.hpp"
#include <glm/glm.hpp>

namespace {
constexpr float kBound = 700.0f;
}

BulletCleanupSystem::BulletCleanupSystem(ecs::entity player)
    : _player(player)
{
}

void BulletCleanupSystem::execute(float, Accessor sys_con, ecs::Command &command)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!flow.is_valid() || flow->phase != bullethell::Phase::Playing)
        return;

    auto &player_transform = sys_con.get<ecs::Transform>(_player);
    if (!player_transform)
        return;
    Vec3 player_pos = player_transform->get_local_position();

    auto out_of_bounds = [&player_pos](Vec3 const& pos) {
        return glm::length(glm::vec2{pos.x - player_pos.x, pos.y - player_pos.y}) > kBound;
    };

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
