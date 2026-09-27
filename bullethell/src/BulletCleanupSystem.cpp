#include "BulletCleanupSystem.hpp"
#include "ecs/Command.hpp"
#include <glm/glm.hpp>
#include <utility>

namespace {
constexpr float kBound = 700.0f;
// Momentum a bullet hands to what it strikes (mass * speed): a 2-mass
// crate gets ~55 units/s per hit.
constexpr float kShove = 110.0f;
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

    auto contacts = sys_con.event<physics::Contact3DEvent>();
    auto world = sys_con.resource<physics::PhysicsWorld3D>();
    if (contacts.is_valid()) {
        for (auto const& hit : contacts->read()) {
            if (!hit.trigger)
                continue;
            for (auto const& [bullet, other] : { std::pair{hit.entity_a, hit.entity_b}, std::pair{hit.entity_b, hit.entity_a} }) {
                bool const player_bullet = static_cast<bool>(sys_con.get<bullethell::PlayerBullet>(bullet));
                bool const enemy_bullet = static_cast<bool>(sys_con.get<bullethell::EnemyBullet>(bullet));
                // Robots and the player take their own hits.
                if ((player_bullet && sys_con.get<bullethell::Enemy>(other))
                    || (enemy_bullet && other == _player)
                    || (!player_bullet && !enemy_bullet))
                    continue;

                command.delete_entity(bullet);
                auto &body = sys_con.get<physics::RigidBody3D>(bullet);
                if (body && world.is_valid() && glm::length(body->linear_velocity) > 0.0f)
                    world->apply_impulse(static_cast<std::size_t>(other), glm::normalize(body->linear_velocity) * kShove, hit.point);
            }
        }
    }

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
