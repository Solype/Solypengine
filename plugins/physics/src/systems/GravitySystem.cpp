#include "systems/GravitySystem.hpp"
#include "ecs/Command.hpp"
#include <utility>
#include <vector>

void GravitySystem::execute(float dt, Accessor sys_con, ecs::Command &command)
{
    // Built locally and published in one replace(), same reasoning as
    // CollisionSystem: a consumer sharing no component with this system
    // may be reading the queue concurrently.
    std::vector<physics::LandedEvent> landed;

    for (auto [entity, transform, airborne] : sys_con.query<ecs::Transform, physics::Airborne>()) {
        Vec3 pos = transform.get_local_position();
        airborne.vertical_speed -= airborne.gravity * dt;
        pos.z += airborne.vertical_speed * dt;

        if (pos.z <= 0.0f) {
            pos.z = 0.0f;
            landed.push_back({ entity });
            command.remove_component<physics::Airborne>(entity);
        }
        transform.set_local_position(pos);
    }

    auto events = sys_con.event<physics::LandedEvent>();
    if (events.is_valid())
        events->replace(std::move(landed));
}
