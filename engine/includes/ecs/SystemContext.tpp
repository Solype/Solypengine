#pragma once
// #include <optional>
// #include <stdexcept>
#include <stdexcept>
#include <string>
#include <utility>

#include "Registry.hpp"
#include "SystemContext.hpp"
#include "Query.hpp"
// #include "ecs/Entity.hpp"

template<typename... Components>
ecs::Query<Components...> ecs::SystemContext::query()
{
    return Query<Components...>(_registry.template get_components<Components>()...);
}

template<typename T>
ecs::Resource<T> ecs::SystemContext::resource()
{
    return _registry.resource<T>();
}

template<typename T>
const ecs::Resource<T> ecs::SystemContext::resource() const
{
    return  _registry.resource<T>();
}

template<typename T, typename... Args>
ecs::Resource<T> ecs::SystemContext::add_resource(Args &&...args)
{
    return ecs::Resource<T>(&_registry.emplace_resource<T>(std::forward<Args>(args)...));
}

template<typename T>
std::optional<T>& ecs::SystemContext::get(ecs::entity e)
{
    if (!_registry.is_entity_valid(e)) {
        throw std::runtime_error("You are trying to get component of a non valid enity " + std::to_string(static_cast<size_t>(e)));
    }
    return this->_registry.get_components<T>()[e];
}
