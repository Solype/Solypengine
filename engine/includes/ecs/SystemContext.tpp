#pragma once
#include <optional>
#include <utility>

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
std::optional<T>& ecs::SystemContext::get(ecs::entity e)
{
    return this->_registry.get_components<T>()[e];
}

template<typename T, typename... Args>
T& ecs::SystemContext::add(ecs::entity e, Args &&...p)
{
    return this->_registry.emplace_component<T>(e, std::forward<Args>(p)...);
}

template<typename T>
T& ecs::SystemContext::force_get(ecs::entity e)
{
    auto &opt = this->get<T>(e);

    if (!opt) {
        return this->add<T>(e);
    } else {
        return *opt;
    }
}
