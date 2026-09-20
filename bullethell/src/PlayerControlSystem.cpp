#include "PlayerControlSystem.hpp"
#include "Bullet.hpp"
#include "ecs/Command.hpp"
#include "components/GlobalTransform.hpp"
#include "graphics/Color.hpp"
#include "components/components2d.hpp"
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
    auto stats = sys_con.resource<bullethell::Stats>();
    if (stats.is_valid() && stats->game_over)
        return;

    auto cursor = sys_con.event<input::CursorMovedEvent>();
    if (cursor.is_valid()) {
        for (auto const& moved : cursor->read()) {
            _cursor_x = moved.x;
            _cursor_y = moved.y;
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

    glm::vec2 move{0.0f, 0.0f};
    if (input->pressed(input::KeyCode::D)) move.x += 1.0f;
    if (input->pressed(input::KeyCode::Q)) move.x -= 1.0f;
    if (input->pressed(input::KeyCode::Z)) move.y -= 1.0f;
    if (input->pressed(input::KeyCode::S)) move.y += 1.0f;
    velocity->set(move, speed);

    // Aim direction: from the player to the cursor's world position.
    // GetMousePosition() (behind CursorMovedEvent) is screen space,
    // top-left origin, centered on the CAMERA target — which, now that
    // CameraFollowSystem snaps the camera onto the player every frame,
    // is the player's own position, not the world origin. So the cursor's
    // world position needs the player's position added back in before
    // subtracting it again to get a direction — skipping the add (as
    // before camera-follow existed) put the aim increasingly off the
    // further the player wandered from the origin.
    auto window_info = sys_con.resource<renderer::WindowInfo>();
    glm::vec2 aim_dir{0.0f, -1.0f};
    if (window_info.is_valid()) {
        float half_width = window_info->width / 2.0f;
        float half_height = window_info->height / 2.0f;
        glm::vec2 cursor_world{
            (_cursor_x - half_width) + pos.x,
            (_cursor_y - half_height) + pos.y
        };
        glm::vec2 to_cursor{ cursor_world.x - pos.x, cursor_world.y - pos.y };
        float len = glm::length(to_cursor);
        if (len > 0.0001f)
            aim_dir = to_cursor / len;
    }

    // Rotate the player to face the aim direction — purely visual, but it
    // makes "aiming" something you can actually see, not just infer from
    // where bullets end up.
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
        bullet_transform.set_local_position(pos);

        physics::Velocity bullet_velocity;
        bullet_velocity.set(aim_dir, 500.0f);

        command.create_entity(
            ecs::GlobalTransform{},
            bullet_transform,
            bullethell::PlayerBullet{},
            bullet_velocity,
            components2d::Circle{ 4.0f, renderer::Color::White },
            physics::Collider2D{ glm::vec2{4.0f, 4.0f} }
        );
    }
}
