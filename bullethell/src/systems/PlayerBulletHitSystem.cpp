#include "PlayerBulletHitSystem.hpp"
#include "systems/PhysicsSystem3D.hpp"
#include "NetPlayers.hpp"
#include "BulletCleanupSystem.hpp"
#include "Collision.hpp"
#include "ecs/Command.hpp"
#include <algorithm>
#include <vector>

namespace {
// Speed a killed robot is thrown back along the shot, and up.
constexpr float kKnockback = 140.0f;
constexpr float kHop = 160.0f;
}

void PlayerBulletHitSystem::setup(ecs::SystemSetup& setup)
{
    setup.only_if(bullethell::simulates_world).after<PhysicsSystem3D>().after<BulletCleanupSystem>();
}

void PlayerBulletHitSystem::execute(float, Accessor sys_con, ecs::Command &command)
{
    auto events = sys_con.event<physics::Contact3DEvent>();
    auto stats = sys_con.resource<bullethell::Stats>();
    if (!events.is_valid() || !stats.is_valid())
        return;

    // Deletion is deferred (Command::flush() runs at end of frame), so an
    // entity stays "valid" for the rest of this loop even after we've
    // queued its deletion — track what we've already consumed this frame
    // so two bullets hitting the same enemy in one frame don't double-
    // count the kill. A plain vector + linear scan rather than a hash
    // set: this is at most a couple of entities per frame in practice.
    std::vector<ecs::entity> consumed;

    for (auto const& hit : events->read()) {
        if (!hit.trigger)
            continue;
        for (auto const& [a, b] : { std::pair{hit.entity_a, hit.entity_b}, std::pair{hit.entity_b, hit.entity_a} }) {
            bool const already_consumed = std::find(consumed.begin(), consumed.end(), a) != consumed.end()
                || std::find(consumed.begin(), consumed.end(), b) != consumed.end();
            if (already_consumed)
                continue;

            auto &bullet = sys_con.get<bullethell::PlayerBullet>(a);
            auto &enemy = sys_con.get<bullethell::Enemy>(b);
            if (!bullet || !enemy || sys_con.get<bullethell::Dying>(b))
                continue;

            glm::vec3 shot{0.0f};
            if (auto &bullet_body = sys_con.get<physics::RigidBody3D>(a); bullet_body && glm::length(bullet_body->linear_velocity) > 0.0f)
                shot = glm::normalize(bullet_body->linear_velocity);

            command.delete_entity(a);
            if (auto &collider = sys_con.get<physics::Collider3D>(b)) {
                collider->channels = bullethell::channel::kDebris;
                // Slides to a stop instead of gliding away (live robots are
                // frictionless, see EnemySpawnSystem).
                collider->friction = 0.8f;
            }
            if (auto &body = sys_con.get<physics::RigidBody3D>(b))
                body->linear_velocity = { shot.x * kKnockback, shot.y * kKnockback, body->linear_velocity.z + kHop };
            command.add_component(b, bullethell::Dying{ .remaining = bullethell::kCorpseDuration });
            consumed.push_back(a);
            consumed.push_back(b);
            stats->kills += 1;
            break;
        }
    }
}
