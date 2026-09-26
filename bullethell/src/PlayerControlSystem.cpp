#include "PlayerControlSystem.hpp"
#include "Bullet.hpp"
#include "ecs/Command.hpp"
#include "components/GlobalTransform.hpp"
#include "graphics/Color.hpp"
#include "graphics/components3d.hpp"
#include "components/Collider2D.hpp"
#include "components/Velocity.hpp"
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
    if (!flow.is_valid() || flow->phase != bullethell::Phase::Playing) {
        _mouse_frames_to_skip = 2;
        return;
    }
    bool const skip_mouse = _mouse_frames_to_skip > 0;
    if (skip_mouse)
        --_mouse_frames_to_skip;

    // Radians of yaw per pixel of horizontal mouse movement.
    constexpr float kMouseSensitivity = 0.003f;

    auto cursor = sys_con.event<input::CursorMovedEvent>();
    if (cursor.is_valid()) {
        // Increasing yaw turns forward toward the camera's screen-right
        // (d(forward)/d(yaw) == right, see below), so moving the mouse
        // right turns right.
        for (auto const& moved : cursor->read()) {
            if (!skip_mouse)
                _yaw += moved.dx * kMouseSensitivity;
        }
    }

    auto input = sys_con.resource<input::ButtonInput<input::KeyCode>>();
    if (!input.is_valid())
        return;

    auto &transform = sys_con.get<ecs::Transform>(_player);
    auto &velocity = sys_con.get<physics::Velocity>(_player);
    if (!transform || !velocity)
        return;

    const float speed = 220.0f;
    Vec3 pos = transform->get_local_position();

    // forward is where the camera looks (it sits behind this facing);
    // right is screen-right for that camera — the renderer maps gameplay
    // (x, y) onto its (x, z) ground plane with Y up, where screen-right
    // is cross(forward, up), which comes back out as (-forward.y,
    // forward.x) in gameplay space.
    glm::vec2 const forward{ std::cos(_yaw), std::sin(_yaw) };
    glm::vec2 const right{ -forward.y, forward.x };

    glm::vec2 move{0.0f, 0.0f};
    if (input->pressed(input::KeyCode::Z)) move += forward;
    if (input->pressed(input::KeyCode::S)) move -= forward;
    if (input->pressed(input::KeyCode::D)) move += right;
    if (input->pressed(input::KeyCode::Q)) move -= right;
    velocity->set(move, speed);

    // Face forward. Built the same way the renderer's third-person camera
    // expects to read it back (forward == -local Y after rotation — see
    // RaylibRenderSystem), so the camera ends up exactly behind this.
    glm::vec2 const aim_dir = forward;
    float aim_angle = glm::degrees(std::atan2(aim_dir.y, aim_dir.x)) + 90.0f;
    transform->set_local_rotation(glm::angleAxis(glm::radians(aim_angle), Vec3{0.0f, 0.0f, 1.0f}));

    auto mouse_buttons = sys_con.resource<input::ButtonInput<input::MouseButton>>();
    bool firing = mouse_buttons.is_valid() && mouse_buttons->pressed(input::MouseButton::Left);

    _shoot_cooldown -= dt;
    if (firing && _shoot_cooldown <= 0.0f) {
        _shoot_cooldown = 0.15f;

        // TransformSystem recomputes GlobalTransform from this Transform
        // every frame — the GlobalTransform{} here is just a placeholder.
        ecs::Transform bullet_transform;
        // From the barrel's tip (see BulletHellGame's barrel entity), not
        // the player's center.
        constexpr float kMuzzleDistance = 18.0f;
        bullet_transform.set_local_position({ pos.x + forward.x * kMuzzleDistance, pos.y + forward.y * kMuzzleDistance, 0.0f });

        physics::Velocity bullet_velocity;
        bullet_velocity.set(aim_dir, 500.0f);

        command.create_entity(
            ecs::GlobalTransform{},
            bullet_transform,
            bullethell::PlayerBullet{},
            bullet_velocity,
            components3d::Sphere3D{ 4.0f, renderer::Color::White },
            physics::Collider2D{ glm::vec2{4.0f, 4.0f} }
        );
    }
}
