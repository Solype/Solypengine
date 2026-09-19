#include "DemoMovementSystem.hpp"
#include "ecs/Command.hpp"
#include <raylib.h>

DemoMovementSystem::DemoMovementSystem(ecs::entity parent, ecs::entity child1, ecs::entity child2)
    : _parent(parent), _child1(child1), _child2(child2)
{
}

void DemoMovementSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    const float speed = 50.0f;

    {
        auto &transform = sys_con.get<ecs::Transform>(_parent);
        Vec3 pos = transform->get_local_position();
        if (IsKeyDown(KEY_RIGHT)) pos.x += speed * dt;
        if (IsKeyDown(KEY_LEFT))  pos.x -= speed * dt;
        if (IsKeyDown(KEY_UP))    pos.y -= speed * dt; // écran: y vers le haut
        if (IsKeyDown(KEY_DOWN))  pos.y += speed * dt;
        transform->set_local_position(pos);
    }

    {
        auto &transform = sys_con.get<ecs::Transform>(_child1);
        Vec3 pos = transform->get_local_position();
        if (IsKeyDown(KEY_D)) pos.x += speed * dt;
        if (IsKeyDown(KEY_A)) pos.x -= speed * dt;
        if (IsKeyDown(KEY_W)) pos.y -= speed * dt;
        if (IsKeyDown(KEY_S)) pos.y += speed * dt;
        transform->set_local_position(pos);
    }

    {
        auto &transform = sys_con.get<ecs::Transform>(_child2);
        Vec3 pos = transform->get_local_position();
        if (IsKeyDown(KEY_L)) pos.x += speed * dt;
        if (IsKeyDown(KEY_J)) pos.x -= speed * dt;
        if (IsKeyDown(KEY_I)) pos.y -= speed * dt;
        if (IsKeyDown(KEY_K)) pos.y += speed * dt;
        transform->set_local_position(pos);
    }
}
