#include "DemoCollisionSystem.hpp"
#include "ecs/Command.hpp"
#include <cstdio>

void DemoCollisionSystem::execute(float, Accessor sys_con, ecs::Command&)
{
    auto events = sys_con.resource<ecs::Event<physics::CollisionEvent>>();
    if (!events.is_valid())
        return;

    for (auto const& event : events.get()->read()) {
        printf("Collision between entity %zu and entity %zu\n",
            static_cast<std::size_t>(event.entity_a),
            static_cast<std::size_t>(event.entity_b));
    }
}
