#include "DemoMovementSystem.hpp"
#include "ecs/Command.hpp"

DemoMovementSystem::DemoMovementSystem(ecs::entity parent, ecs::entity child1, ecs::entity camera)
    : _parent(parent), _child1(child1), _camera(camera)
{
}

void DemoMovementSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    auto input = sys_con.resource<::input::ButtonInput<::input::KeyCode>>();
    if (!input.is_valid())
        return;

    auto is_down = [&](::input::KeyCode key) { return input.get()->pressed(key); };
    const float speed = 50.0f;

    {
        auto &transform = sys_con.get<ecs::Transform>(_parent);
        Vec3 pos = transform->get_local_position();
        if (is_down(::input::KeyCode::Right)) pos.x += speed * dt;
        if (is_down(::input::KeyCode::Left))  pos.x -= speed * dt;
        if (is_down(::input::KeyCode::Up))    pos.y -= speed * dt; // écran: y vers le haut
        if (is_down(::input::KeyCode::Down))  pos.y += speed * dt;
        transform->set_local_position(pos);
    }

    {
        auto &transform = sys_con.get<ecs::Transform>(_child1);
        Vec3 pos = transform->get_local_position();
        if (is_down(::input::KeyCode::D)) pos.x += speed * dt;
        if (is_down(::input::KeyCode::A)) pos.x -= speed * dt;
        if (is_down(::input::KeyCode::W)) pos.y -= speed * dt;
        if (is_down(::input::KeyCode::S)) pos.y += speed * dt;
        transform->set_local_position(pos);
    }

    // Camera — takes the keys the removed third ball used to move on.
    {
        auto &transform = sys_con.get<ecs::Transform>(_camera);
        Vec3 pos = transform->get_local_position();
        if (is_down(::input::KeyCode::L)) pos.x += speed * dt;
        if (is_down(::input::KeyCode::J)) pos.x -= speed * dt;
        if (is_down(::input::KeyCode::I)) pos.y -= speed * dt;
        if (is_down(::input::KeyCode::K)) pos.y += speed * dt;
        transform->set_local_position(pos);
    }
}
