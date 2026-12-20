#include "LifetimeSystem.hpp"

void LifetimeSystem::execute(float dt, Accessor sys, ecs::Command& command)
{
    for (auto [entity, lifetime] : sys.query<tactical::Lifetime>())
        if ((lifetime.left -= dt) <= 0.0f)
            command.delete_entity(entity);
}
