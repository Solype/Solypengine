#pragma once
#include "../SystemAccessor.hpp"

template <typename... Components, typename... Resources, typename... Events>
ecs::SystemAccessor<ecs::Components<Components...>, ecs::Resources<Resources...>, ecs::Events<Events...>>::SystemAccessor(SystemContext& con)
    : _context(con)
{
}

template <typename... Components, typename... Resources, typename... Events>
template <typename... SpeComp>
auto ecs::SystemAccessor<ecs::Components<Components...>, ecs::Resources<Resources...>, ecs::Events<Events...>>::query()
{
    static_assert((detail::is_one_of_v<SpeComp, Components...> && ...), "SystemAccessor::query : one of the required components is not declared in this system's component list");
    return _context.query<SpeComp...>();
}

template <typename... Components, typename... Resources, typename... Events>
template <typename T>
auto &ecs::SystemAccessor<ecs::Components<Components...>, ecs::Resources<Resources...>, ecs::Events<Events...>>::get(ecs::entity e)
{
    static_assert(detail::is_one_of_v<T, Components...>, "SystemAccessor::get : this component is not declared in this system's component list");
    return _context.get<T>(e);
}

template <typename... Components, typename... Resources, typename... Events>
template <typename T>
sparse_array<T> &ecs::SystemAccessor<ecs::Components<Components...>, ecs::Resources<Resources...>, ecs::Events<Events...>>::components()
{
    static_assert(detail::is_one_of_v<T, Components...>, "SystemAccessor::components : this component is not declared in this system's component list");
    return _context.components<T>();
}

template <typename... Components, typename... Resources, typename... Events>
bool ecs::SystemAccessor<ecs::Components<Components...>, ecs::Resources<Resources...>, ecs::Events<Events...>>::is_entity_valid(ecs::entity e)
{
    return _context.is_valid(e);
}

template <typename... Components, typename... Resources, typename... Events>
ecs::entity ecs::SystemAccessor<ecs::Components<Components...>, ecs::Resources<Resources...>, ecs::Events<Events...>>::entity_from_index(std::size_t index)
{
    return _context.entity_from_index(index);
}

template <typename... Components, typename... Resources, typename... Events>
std::size_t ecs::SystemAccessor<ecs::Components<Components...>, ecs::Resources<Resources...>, ecs::Events<Events...>>::entity_count()
{
    return _context.entity_count();
}

template <typename... Components, typename... Resources, typename... Events>
template <typename T>
ecs::Resource<T> ecs::SystemAccessor<ecs::Components<Components...>, ecs::Resources<Resources...>, ecs::Events<Events...>>::resource()
{
    static_assert(detail::is_one_of_v<T, Resources...>, "SystemAccessor::resource : this resource is not declared in this system's resource list");
    return _context.resource<T>();
}

template <typename... Components, typename... Resources, typename... Events>
template <typename T>
ecs::Resource<ecs::Event<T>> ecs::SystemAccessor<ecs::Components<Components...>, ecs::Resources<Resources...>, ecs::Events<Events...>>::event()
{
    static_assert(detail::is_one_of_v<T, Events...>, "SystemAccessor::event : this event is not declared in this system's event list");
    return _context.event<T>();
}
