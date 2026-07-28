#pragma once
#include <optional>

#include "Registry.hpp"
#include "SystemContext.hpp"
#include "Query.hpp"
#include "ecs/Entity.hpp"

template<typename T>
bool ecs::Resource<T>::is_valid() const
{
    return this->_resource != nullptr;
}

template<typename T>
ecs::Resource<T>::Resource(T*data):
    _resource(data)
{}

template<typename T>
T* ecs::Resource<T>::get()
{
    return this->_resource;
}

template<typename T>
const T* ecs::Resource<T>::get() const
{
    return this->_resource;
}

template<typename... Components>
ecs::Query<Components...> ecs::SystemContext::query()
{
    return Query<Components...>(_registry.template get_components<Components>()...);
}

template<typename T>
ecs::Resource<T> ecs::SystemContext::resource()
{
}

template<typename T>
std::optional<T>& ecs::SystemContext::get(ecs::entity&e)
{
    return this->_registry.get_components<T>()[e];
}
