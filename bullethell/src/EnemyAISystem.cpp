#include "EnemyAISystem.hpp"
#include "Bullet.hpp"
#include "ecs/Command.hpp"
#include "components/GlobalTransform.hpp"
#include "graphics/Color.hpp"
#include "graphics/components3d.hpp"
#include "components/Collider2D.hpp"
#include "components/RigidBody.hpp"
#include "components/Velocity.hpp"
#include "spatialgrid/SpatialGrid.hpp"
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace {
constexpr float kMoveSpeed = 45.0f;
constexpr float kShootInterval = 1.4f;
constexpr float kBulletSpeed = 150.0f;
// Distance from the player past which an enemy is considered lost rather
// than pursuing — relative to the player, not a fixed world position,
// since the camera follows the player wherever it wanders.
constexpr float kBound = 700.0f;
}

EnemyAISystem::EnemyAISystem(ecs::entity player)
    : _player(player)
{
}

void EnemyAISystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!flow.is_valid() || flow->phase != bullethell::Phase::Playing)
        return;

    auto &player_transform = sys_con.get<ecs::Transform>(_player);
    if (!player_transform)
        return;

    Vec3 player_pos = player_transform->get_local_position();
    auto grid = sys_con.resource<physics::SpatialGrid>();

    for (auto [entity, enemy] : sys_con.query<bullethell::Enemy>()) {
        auto &transform = sys_con.get<ecs::Transform>(entity);
        auto &velocity = sys_con.get<physics::Velocity>(entity);
        if (!transform || !velocity)
            continue;

        // Still dropping in (EnemySpawnSystem): no chasing or shooting
        // until it lands. Already killed: EnemyDeathSystem owns it now.
        if (sys_con.get<physics::Airborne>(entity) || sys_con.get<bullethell::Dying>(entity))
            continue;

        Vec3 pos = transform->get_local_position();

        glm::vec2 to_player{ player_pos.x - pos.x, player_pos.y - pos.y };
        float len = glm::length(to_player);
        glm::vec2 direction = len > 0.0001f ? to_player / len : glm::vec2{0.0f, 1.0f};

        // Face the player — same rotation convention as the player itself
        // (forward = local -Y, see PlayerControlSystem), which is what the
        // robot's MeshRenderer rotation fix-up expects. Also turns its
        // square collider, which is harmless.
        float const facing_deg = glm::degrees(std::atan2(direction.y, direction.x)) + 90.0f;
        transform->set_local_rotation(glm::angleAxis(glm::radians(facing_deg), Vec3{0.0f, 0.0f, 1.0f}));

        // Back to walking once a punch (fired alongside each shot, below)
        // has played through.
        auto &anim = sys_con.get<components3d::SkeletalAnimation>(entity);
        if (anim && anim->clip == bullethell::robot::kClipPunch && anim->time >= bullethell::robot::kPunchDuration) {
            anim->clip = bullethell::robot::kClipWalking;
            anim->time = 0.0f;
            anim->looping = true;
        }

        glm::vec2 desired = direction * kMoveSpeed;

        // Deflect around anything already touched instead of plowing
        // straight into it (see the header comment for why). Reads last
        // frame's grid snapshot, since this system runs before
        // MovementSystem rebuilds it this frame — one frame stale is fine
        // for a steering heuristic.
        auto &collider = sys_con.get<physics::Collider2D>(entity);
        auto &rigid_body = sys_con.get<physics::RigidBody>(entity);
        if (collider && rigid_body && grid.is_valid()) {
            glm::vec2 const pos2d{ pos.x, pos.y };
            physics::AABB const query_box{ pos2d - collider->half_extents, pos2d + collider->half_extents };
            float const my_radius = (collider->half_extents.x + collider->half_extents.y) * 0.5f;

            grid->for_each_near(query_box, [&](ecs::entity other) {
                if (other == entity)
                    return;
                auto &other_transform = sys_con.get<ecs::Transform>(other);
                auto &other_collider = sys_con.get<physics::Collider2D>(other);
                auto &other_rigid_body = sys_con.get<physics::RigidBody>(other);
                if (!other_transform || !other_collider || !other_rigid_body)
                    return;

                Vec3 const other_pos = other_transform->get_local_position();
                glm::vec2 const delta{ pos.x - other_pos.x, pos.y - other_pos.y };
                float const dist = glm::length(delta);
                float const contact_dist = my_radius + (other_collider->half_extents.x + other_collider->half_extents.y) * 0.5f;
                if (dist < 0.0001f || dist >= contact_dist)
                    return;

                glm::vec2 const normal = delta / dist; // points from `other` toward this entity
                float const into = glm::dot(desired, -normal);
                if (into > 0.0f)
                    desired += normal * into; // cancel only the component driving into `other`
            });
        }

        velocity->set(desired, glm::length(desired));

        if (len > kBound) {
            command.delete_entity(entity);
            continue;
        }

        enemy.shoot_timer += dt;
        if (enemy.shoot_timer < kShootInterval)
            continue;
        enemy.shoot_timer = 0.0f;

        if (anim) {
            anim->clip = bullethell::robot::kClipPunch;
            anim->time = 0.0f;
            anim->looping = false;
        }

        ecs::Transform bullet_transform;
        bullet_transform.set_local_position(pos);

        physics::Velocity bullet_velocity;
        bullet_velocity.set(direction, kBulletSpeed);

        command.create_entity(
            ecs::GlobalTransform{},
            bullet_transform,
            bullethell::EnemyBullet{},
            bullet_velocity,
            components3d::Sphere3D{ 4.0f, renderer::Color::Red },
            physics::Collider2D{ glm::vec2{4.0f, 4.0f} }
        );
    }
}
