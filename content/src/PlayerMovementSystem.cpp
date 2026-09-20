#include "PlayerMovementSystem.hpp"
#include "ecs/Command.hpp"

PlayerMovementSystem::PlayerMovementSystem(ecs::entity player)
    : _player(player)
{
}

void PlayerMovementSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto input = sys_con.resource<input::ButtonInput<input::KeyCode>>();
    if (!input.is_valid())
        return;

    auto &velocity = sys_con.get<physics::Velocity>(_player);
    if (!velocity)
        return;

    const float speed = 200.0f;
    glm::vec2 move{0.0f, 0.0f};

    if (input->pressed(input::KeyCode::Right)) move.x += 1.0f;
    if (input->pressed(input::KeyCode::Left))  move.x -= 1.0f;
    if (input->pressed(input::KeyCode::Up))    move.y -= 1.0f;
    if (input->pressed(input::KeyCode::Down))  move.y += 1.0f;

    velocity->value = move * speed;
}
