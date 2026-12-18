#include "systems/TickBehaviorSystem.hpp"

void TickBehaviorSystem::execute(float dt, Accessor sys_con, ecs::Command& command)
{
    if (dt <= 0.0f)
        return;
    for (auto [entity, behavior] : sys_con.query<ecs::TickBehavior>())
        if (behavior.on_tick)
            behavior.on_tick(_reg, entity, dt, command);
}
