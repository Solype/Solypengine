#include "PlayerControlSystem.hpp"
#include "Bullet.hpp"
#include "Collision.hpp"
#include "Controls.hpp"
#include "ecs/Command.hpp"
#include "components/GlobalTransform.hpp"
#include "graphics/Color.hpp"
#include "graphics/components3d.hpp"
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

PlayerControlSystem::PlayerControlSystem(ecs::entity player)
    : _player(player)
{
}

void PlayerControlSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto flow = sys_con.resource<bullethell::GameFlow>();
    if (!flow.is_valid() || flow->phase != bullethell::Phase::Playing)
        return;

    auto &transform = sys_con.get<ecs::Transform>(_player);
    auto &body = sys_con.get<physics::RigidBody3D>(_player);
    auto &player_input = sys_con.get<input::PlayerInput>(_player);
    if (!transform || !body || !player_input)
        return;

    const float speed = 220.0f;
    // Straight up; ~75 units high under the default gravity.
    constexpr float kJumpSpeed = 380.0f;
    Vec3 pos = transform->get_local_position();

    // forward is where the camera looks (it sits behind this facing);
    // right is screen-right for that camera — the renderer maps gameplay
    // (x, y) onto its (x, z) ground plane with Y up, where screen-right
    // is cross(forward, up), which comes back out as (-forward.y,
    // forward.x) in gameplay space.
    glm::vec2 const forward{ std::cos(player_input->axes[bullethell::controls::kYawAxis]), std::sin(player_input->axes[bullethell::controls::kYawAxis]) };
    glm::vec2 const right{ -forward.y, forward.x };

    glm::vec2 move{0.0f, 0.0f};
    if (player_input->held(bullethell::controls::kForward)) move += forward;
    if (player_input->held(bullethell::controls::kBack)) move -= forward;
    if (player_input->held(bullethell::controls::kRight)) move += right;
    if (player_input->held(bullethell::controls::kLeft)) move -= right;
    if (glm::length(move) > 0.0f)
        move = glm::normalize(move) * speed;
    float vertical = body->linear_velocity.z;
    if (player_input->just_pressed(bullethell::controls::kJump) && body->grounded)
        vertical = kJumpSpeed;
    body->linear_velocity = { move.x, move.y, vertical };

    // Face forward. Built the same way the renderer's third-person camera
    // expects to read it back (forward == -local Y after rotation — see
    // RaylibRenderSystem), so the camera ends up exactly behind this.
    glm::vec2 const aim_dir = forward;
    float aim_angle = glm::degrees(std::atan2(aim_dir.y, aim_dir.x)) + 90.0f;
    transform->set_local_rotation(glm::angleAxis(glm::radians(aim_angle), Vec3{0.0f, 0.0f, 1.0f}));

    bool const firing = player_input->held(bullethell::controls::kFire);

    _shoot_cooldown -= dt;
    if (firing && _shoot_cooldown <= 0.0f) {
        _shoot_cooldown = 0.15f;

        // TransformSystem recomputes GlobalTransform from this Transform
        // every frame — the GlobalTransform{} here is just a placeholder.
        ecs::Transform bullet_transform;
        // From the barrel's tip (see BulletHellGame's barrel entity), not
        // the player's center, at the player's own height (it may be
        // mid-jump).
        constexpr float kMuzzleDistance = 18.0f;
        bullet_transform.set_local_position({
            pos.x + forward.x * kMuzzleDistance,
            pos.y + forward.y * kMuzzleDistance,
            pos.z + bullethell::kBulletHeight
        });

        command.create_entity(
            ecs::GlobalTransform{},
            bullet_transform,
            bullethell::PlayerBullet{},
            components3d::Sphere3D{ 4.0f, renderer::Color::White },
            // Small and quick: doesn't hide markers nor block picking.
            components3d::NotOccluding{},
            bullethell::bullet_collider(bullethell::channel::kPlayerShots),
            bullethell::bullet_body(glm::vec3{ aim_dir, 0.0f }, 500.0f)
        );
    }
}
