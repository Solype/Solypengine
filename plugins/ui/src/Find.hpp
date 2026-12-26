#pragma once

#include "ecs/Registry.hpp"

namespace ui {

// The entity's T, or nullptr.
template<typename T>
T *find(sparse_array<T>& all, std::size_t entity)
{
    return all.contains(entity) ? &*all[entity] : nullptr;
}
template<typename T>
T *find(ecs::registry& reg, ecs::entity entity)
{
    return find(reg.get_components<T>(), entity);
}

}
