#pragma once
#include <stdexcept>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>

#include "../Registry.hpp"
#include "../SystemContext.hpp"
#include "../Query.hpp"

template<typename... Components>
ecs::Query<Components...> ecs::SystemContext::query()
{
    return Query<Components...>(_registry.generations(), _registry.template get_components<std::remove_const_t<Components>>()...);
}

template<typename... Components, typename Func>
void ecs::SystemContext::foreach(Func &&func)
{
    static_assert(std::is_invocable_v<Func&, entity, Components&...>,
        "SystemContext::foreach<Components...>: func must be callable as func(entity, Components&...)");

    auto shared = query<Components...>();
    if (shared.size_hint() < kForeachAlone) {
        for (auto item : shared)
            std::apply(func, item);
        return;
    }
    _registry.share(kForeachShares, [&](std::size_t part) {
        auto const last = shared.split(part + 1, kForeachShares);
        for (auto it = shared.split(part, kForeachShares); it != last; ++it)
            std::apply(func, *it);
    });
}

template<typename T>
ecs::Resource<T> ecs::SystemContext::resource()
{
    return _registry.resource<T>();
}

template<typename T, typename... Args>
ecs::Resource<T> ecs::SystemContext::add_resource(Args &&...args)
{
    _registry.emplace_resource<T>(std::forward<Args>(args)...);
    return _registry.resource<T>();
}

template<typename T>
ecs::Resource<ecs::Event<T>> ecs::SystemContext::event()
{
    return _registry.event<T>();
}

template<typename T>
std::optional<T>& ecs::SystemContext::get(ecs::entity e)
{
    if (!_registry.is_entity_valid(e)) {
        throw std::runtime_error("You are trying to get component of a non valid enity " + std::to_string(static_cast<size_t>(e)));
    }
    return this->_registry.get_components<T>()[e];
}

template<typename T>
sparse_array<T>& ecs::SystemContext::components()
{
    return this->_registry.get_components<T>();
}

template<typename T>
std::optional<T> const& ecs::SystemContext::read(ecs::entity e)
{
    if (!_registry.is_entity_valid(e)) {
        throw std::runtime_error("You are trying to get component of a non valid enity " + std::to_string(static_cast<size_t>(e)));
    }
    return std::as_const(this->_registry.get_components<T>())[e];
}
