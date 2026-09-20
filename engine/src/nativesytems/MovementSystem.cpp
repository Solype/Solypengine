#include "nativesytems/MovementSystem.hpp"
#include "ecs/Command.hpp"

void MovementSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    for (auto [entity, velocity] : sys_con.query<physics::Velocity>()) {
        auto &transform = sys_con.get<ecs::Transform>(entity);
        if (!transform)
            continue;

        glm::vec2 v = velocity.vector();
        Vec3 pos = transform->get_local_position();
        pos.x += v.x * dt;
        pos.y += v.y * dt;
        transform->set_local_position(pos);
    }
}
