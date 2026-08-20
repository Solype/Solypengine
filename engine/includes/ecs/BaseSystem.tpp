#pragma once
#include "BaseSystem.hpp"
#include "ecs/Command.hpp"
#include <unordered_set>
#include <typeindex>

template<typename ...Components>
void ecs::BaseSystem<Components...>::run(float dt, ecs::SystemContext &sys_con, Command &command)
{
    SystemAccessor<Components...> accessor(sys_con);
    this->execute(dt, accessor, command);
}

template <typename... Components>
std::unordered_set<std::type_index> ecs::BaseSystem<Components...>::get_dependencies()
{
    return std::unordered_set<std::type_index>{
        typeid(Components)...
    };
}
