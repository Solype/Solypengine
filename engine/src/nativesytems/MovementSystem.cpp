#include "nativesytems/MovementSystem.hpp"
#include "ecs/Command.hpp"

void MovementSystem::execute(float dt, Accessor sys_con, ecs::Command&)
{
    // A multi-component query already only yields entities that have
    // every requested component (as real references, not optionals) —
    // no need to query one and get() the other with a presence check.
    for (auto [entity, transform, velocity] : sys_con.query<ecs::Transform, physics::Velocity>()) {
        glm::vec2 v = velocity.vector();
        Vec3 pos = transform.get_local_position();
        pos.x += v.x * dt;
        pos.y += v.y * dt;
        transform.set_local_position(pos);
    }
}
