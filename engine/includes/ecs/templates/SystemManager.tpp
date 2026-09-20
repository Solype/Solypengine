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
