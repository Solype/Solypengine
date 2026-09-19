#include "PlayerMovementSystem.hpp"
#include "ecs/Command.hpp"

PlayerMovementSystem::PlayerMovementSystem(ecs::entity player)
    : _player(player)
{
}

void PlayerMovementSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    auto input = sys_con.resource<input::ButtonInput<input::KeyCode>>();
    if (!input.is_valid())
        return;

    auto &transform = sys_con.get<ecs::Transform>(_player);
    if (!transform)
        return;

    const float speed = 200.0f;
    Vec3 pos = transform->get_local_position();

    if (input->pressed(input::KeyCode::Right)) pos.x += speed * dt;
    if (input->pressed(input::KeyCode::Left))  pos.x -= speed * dt;
    if (input->pressed(input::KeyCode::Up))    pos.y -= speed * dt;
    if (input->pressed(input::KeyCode::Down))  pos.y += speed * dt;

    transform->set_local_position(pos);
}
