#pragma once

#include "SparseArray.hpp"
#include "Entity.hpp"

template<typename T>
template<typename... Args>
T& ecs::sparse_array<T>::emplace_at(entity e, Args&&... args)
{
    if(e >= components.size())
        components.resize(e + 1);

    if(!components[e].has_value()) {
        active_entities.push_back(e);
    }

    components[e].emplace(std::forward<Args>(args)...);
    return components[e].value();
}

template<typename T>
void ecs::sparse_array<T>::remove(entity e)
{
    if(!contains(e))
        return;

    components[e].reset();
    auto it = std::find(active_entities.begin(), active_entities.end(), e);

    if(it != active_entities.end())
        active_entities.erase(it);
}

template<typename T>
bool ecs::sparse_array<T>::contains(entity e) const
{
    return e < components.size()
        && components[e].has_value();
}

template<typename T>
T& ecs::sparse_array<T>::get(entity e)
{
    return components[e].value();
}

template<typename T>
const T& ecs::sparse_array<T>::get(entity e) const
{
    return components[e].value();
}

template<typename T>
void ecs::sparse_array<T>::clear()
{
    for (auto it : active_entities) {
        components[it].reset();
    }
    active_entities.clear();
}

template<typename T>
const std::vector<ecs::entity>& ecs::sparse_array<T>::entities() const
{
    return active_entities;
}
