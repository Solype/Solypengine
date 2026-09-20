#include "PlayerControlSystem.hpp"
#include "Bullet.hpp"
#include "ecs/Command.hpp"
#include "game/GlobalTransform.hpp"
#include "graphics/Color.hpp"
#include "graphics/components2d.hpp"
#include "physics/Collider2D.hpp"

PlayerControlSystem::PlayerControlSystem(ecs::entity player)
    : _player(player)
{
}

void PlayerControlSystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    auto stats = sys_con.resource<bullethell::Stats>();
    if (stats.is_valid() && stats->game_over)
        return;

    auto input = sys_con.resource<input::ButtonInput<input::KeyCode>>();
    if (!input.is_valid())
        return;

    auto &transform = sys_con.get<ecs::Transform>(_player);
    if (!transform)
        return;

    const float speed = 220.0f;
    Vec3 pos = transform->get_local_position();

    if (input->pressed(input::KeyCode::Right)) pos.x += speed * dt;
    if (input->pressed(input::KeyCode::Left))  pos.x -= speed * dt;
    if (input->pressed(input::KeyCode::Up))    pos.y -= speed * dt;
    if (input->pressed(input::KeyCode::Down))  pos.y += speed * dt;

    transform->set_local_position(pos);

    _shoot_cooldown -= dt;
    if (input->pressed(input::KeyCode::Space) && _shoot_cooldown <= 0.0f) {
        _shoot_cooldown = 0.15f;

        // TransformSystem recomputes GlobalTransform from this Transform
        // every frame — the GlobalTransform{} here is just a placeholder.
        ecs::Transform bullet_transform;
        bullet_transform.set_local_position(pos);

        command.create_entity(
            ecs::GlobalTransform{},
            bullet_transform,
            bullethell::PlayerBullet{ glm::vec2{0.0f, -500.0f} },
            components2d::Circle{ 4.0f, renderer::Color::White },
            physics::Collider2D{ glm::vec2{4.0f, 4.0f} }
        );
    }
}
