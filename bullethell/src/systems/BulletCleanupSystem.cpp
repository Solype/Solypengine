#include "BulletCleanupSystem.hpp"
#include "systems/PhysicsSystem3D.hpp"
#include "EnemyLandingSystem.hpp"
#include "NetPlayers.hpp"
#include "ecs/Command.hpp"
#include <glm/glm.hpp>
#include <utility>
#include <vector>

namespace {
constexpr float kBound = 700.0f;
// Momentum a bullet hands to what it strikes (mass * speed): a 2-mass
// crate gets ~55 units/s per hit.
constexpr float kShove = 110.0f;
}

void BulletCleanupSystem::setup(ecs::SystemSetup& setup)
{
    setup.only_if(bullethell::simulates_world).after<PhysicsSystem3D>().after<EnemyLandingSystem>();
}

void BulletCleanupSystem::execute(float, Accessor sys_con, ecs::Command &command)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!flow.is_valid() || !flow->world_running())
        return;

    // Far from every player (with nobody left, kept until someone comes).
    std::vector<Vec3> const players = bullethell::live_player_positions(sys_con);
    auto out_of_bounds = [&players](Vec3 const& pos) {
        Vec3 nearest { 0.0f };
        float distance = 0.0f;
        return bullethell::nearest_player(players, pos, nearest, distance) && distance > kBound;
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
                    || (enemy_bullet && sys_con.get<bullethell::PlayerAvatar>(other))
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
