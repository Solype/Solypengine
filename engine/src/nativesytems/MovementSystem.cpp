#include "nativesytems/MovementSystem.hpp"
#include "ecs/Command.hpp"

void MovementSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    for (auto [entity, velocity] : sys_con.query<physics::Velocity>()) {
        auto &transform = sys_con.get<ecs::Transform>(entity);
        if (!transform)
            continue;

        Vec3 pos = transform->get_local_position();
        pos.x += velocity.value.x * dt;
        pos.y += velocity.value.y * dt;
        transform->set_local_position(pos);
    }
}
