#pragma once
#include "../BaseSystem.hpp"
#include "ecs/Command.hpp"

template<typename... Components, typename... Resources>
void ecs::BaseSystem<ecs::Components<Components...>, ecs::Resources<Resources...>>::run(float dt, ecs::SystemContext &sys_con, Command &command)
{
    Accessor accessor(sys_con);
    this->execute(dt, accessor, command);
}

template<typename... Components, typename... Resources>
std::unordered_set<std::type_index> ecs::BaseSystem<ecs::Components<Components...>, ecs::Resources<Resources...>>::get_dependencies()
{
    return std::unordered_set<std::type_index>{
        typeid(Components)...,
        typeid(Resources)...
    };
}
