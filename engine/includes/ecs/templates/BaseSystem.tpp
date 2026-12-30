#pragma once
#include "../BaseSystem.hpp"
#include "ecs/Command.hpp"

template<typename... Read, typename... Write, typename... Resources, typename... Events>
void ecs::BaseSystem<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>>::run(float dt, ecs::SystemContext &sys_con, Command &command)
{
    Accessor accessor(sys_con);
    this->execute(dt, accessor, command);
}

template<typename... Read, typename... Write, typename... Resources, typename... Events>
std::unordered_set<std::type_index> ecs::BaseSystem<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>>::get_read_dependencies()
{
    // Neither resources nor events feed the scheduler's conflict-based
    // layering — only components do. Two systems sharing only a resource
    // or an event (no component) can now land in the same layer and run
    // concurrently; see ecs::Resource<T> (Resource.hpp) for how resource
    // access stays safe under that, and ecs::Event<T> (Event.hpp) for
    // events specifically.
    return std::unordered_set<std::type_index>{
        typeid(Read)...
    };
}

template<typename... Read, typename... Write, typename... Resources, typename... Events>
std::unordered_set<std::type_index> ecs::BaseSystem<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>>::get_write_dependencies()
{
    return std::unordered_set<std::type_index>{
        typeid(Write)...
    };
}
