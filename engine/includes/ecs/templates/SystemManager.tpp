#pragma once
#include "../SystemManager.hpp"

template<typename T>
std::optional<ecs::SystemManager::SystemId> ecs::SystemManager::find_system()
{
    for (auto& sys : _all_systems) {
        if (T* found = dynamic_cast<T*>(sys.get()))
            return SystemId(this, found);
    }
    return std::nullopt;
}

template<typename T>
std::vector<ecs::ISystem const*> ecs::SystemManager::remove_systems_of_type()
{
    return remove_systems_if([](ISystem* sys, SystemInfo const&) { return dynamic_cast<T*>(sys) != nullptr; });
}
