#include "EnemyAISystem.hpp"
#include "Bullet.hpp"
#include "Collision.hpp"
#include "EnemySpawnSystem.hpp"
#include "NetPlayers.hpp"
#include "ecs/Command.hpp"
#include "components/GlobalTransform.hpp"
#include "graphics/Color.hpp"
#include "graphics/components3d.hpp"
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <vector>

namespace {
constexpr float kMoveSpeed = 45.0f;
constexpr float kShootInterval = 1.4f;
constexpr float kBulletSpeed = 150.0f;
// Distance from the nearest player past which an enemy is considered lost rather
// than pursuing — relative to the player, not a fixed world position,
// since the camera follows the player wherever it wanders.
constexpr float kBound = 700.0f;
}

void EnemyAISystem::setup(ecs::SystemSetup& setup)
{
    setup.only_if(bullethell::simulates_world).after<EnemySpawnSystem>();
}

void EnemyAISystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!flow.is_valid() || !flow->world_running())
        return;

    // Every robot goes for the player nearest to it.
    std::vector<Vec3> const players = bullethell::live_player_positions(sys_con);

    for (auto [entity, enemy] : sys_con.query<bullethell::Enemy>()) {
        auto &transform = sys_con.get<ecs::Transform>(entity);
        auto &body = sys_con.get<physics::RigidBody3D>(entity);
        if (!transform || !body)
            continue;

        // Still dropping in (EnemySpawnSystem): no chasing or shooting
        // until it lands. Already killed: EnemyDeathSystem owns it now.
        if (!enemy.landed || sys_con.get<bullethell::Dying>(entity))
            continue;

        Vec3 pos = transform->get_local_position();
        Vec3 player_pos { 0.0f };
        float distance = 0.0f;
        if (!bullethell::nearest_player(players, pos, player_pos, distance)) {
            // Nobody to chase (everyone left): wait.
            body->linear_velocity = { 0.0f, 0.0f, body->linear_velocity.z };
            continue;
        }

        glm::vec2 to_player{ player_pos.x - pos.x, player_pos.y - pos.y };
        float len = glm::length(to_player);
        glm::vec2 direction = len > 0.0001f ? to_player / len : glm::vec2{0.0f, 1.0f};

        // Face the player — same rotation convention as the player itself
        // (forward = local -Y, see PlayerControlSystem), which is what the
        // robot's MeshRenderer rotation fix-up expects. Also turns its
        // box collider (its rotation is locked against the physics, not
        // against this).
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

        // Horizontal only: gravity keeps its vertical speed (a robot
        // walking off a crate falls).
        glm::vec2 const desired = direction * kMoveSpeed;
        body->linear_velocity = { desired.x, desired.y, body->linear_velocity.z };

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

        // Fired from its chest, just outside its own body.
        ecs::Transform bullet_transform;
        bullet_transform.set_local_position({
            pos.x + direction.x * 12.0f,
            pos.y + direction.y * 12.0f,
            pos.z + bullethell::kBulletHeight
        });

        command.create_entity(
            ecs::GlobalTransform{},
            bullet_transform,
            bullethell::EnemyBullet{},
            components3d::Sphere3D{ 4.0f, renderer::Color::Red },
            // Small and quick: doesn't hide markers nor block picking.
            components3d::NotOccluding{},
            bullethell::bullet_collider(bullethell::channel::kEnemyShots),
            bullethell::bullet_body(glm::vec3{ direction, 0.0f }, kBulletSpeed)
        );
    }
}
