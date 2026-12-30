#pragma once
#include "../SystemAccessor.hpp"

template <typename... Read, typename... Write, typename... Resources, typename... Events>
ecs::SystemAccessor<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>>::SystemAccessor(SystemContext& con)
    : _context(con)
{
}

template <typename... Read, typename... Write, typename... Resources, typename... Events>
template <typename... SpeComp>
auto ecs::SystemAccessor<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>>::query()
{
    static_assert((detail::is_one_of_v<SpeComp, Read..., Write...> && ...), "SystemAccessor::query : one of the required components is not declared in this system's component list");
    return _context.template query<Granted<SpeComp>...>();
}

template <typename... Read, typename... Write, typename... Resources, typename... Events>
template <typename... SpeComp, typename Func>
void ecs::SystemAccessor<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>>::foreach(Func &&func)
{
    static_assert((detail::is_one_of_v<SpeComp, Read..., Write...> && ...), "SystemAccessor::foreach : one of the required components is not declared in this system's component list");
    _context.template foreach<Granted<SpeComp>...>(std::forward<Func>(func));
}

template <typename... Read, typename... Write, typename... Resources, typename... Events>
template <typename T>
auto &ecs::SystemAccessor<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>>::get(ecs::entity e)
{
    static_assert(detail::is_one_of_v<T, Read..., Write...>, "SystemAccessor::get : this component is not declared in this system's component list");
    if constexpr (detail::is_one_of_v<T, Write...>)
        return _context.get<T>(e);
    else
        return _context.read<T>(e);
}

template <typename... Read, typename... Write, typename... Resources, typename... Events>
template <typename T>
auto &ecs::SystemAccessor<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>>::components()
{
    static_assert(detail::is_one_of_v<T, Read..., Write...>, "SystemAccessor::components : this component is not declared in this system's component list");
    if constexpr (detail::is_one_of_v<T, Write...>)
        return _context.components<T>();
    else
        return std::as_const(_context.components<T>());
}

template <typename... Read, typename... Write, typename... Resources, typename... Events>
bool ecs::SystemAccessor<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>>::is_entity_valid(ecs::entity e)
{
    return _context.is_valid(e);
}

template <typename... Read, typename... Write, typename... Resources, typename... Events>
ecs::entity ecs::SystemAccessor<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>>::entity_from_index(std::size_t index)
{
    return _context.entity_from_index(index);
}

template <typename... Read, typename... Write, typename... Resources, typename... Events>
std::size_t ecs::SystemAccessor<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>>::entity_count()
{
    return _context.entity_count();
}

template <typename... Read, typename... Write, typename... Resources, typename... Events>
template <typename T>
ecs::Resource<T> ecs::SystemAccessor<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>>::resource()
{
    static_assert(detail::is_one_of_v<T, Resources...>, "SystemAccessor::resource : this resource is not declared in this system's resource list");
    return _context.resource<T>();
}

template <typename... Read, typename... Write, typename... Resources, typename... Events>
template <typename T>
ecs::Resource<ecs::Event<T>> ecs::SystemAccessor<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>>::event()
{
    static_assert(detail::is_one_of_v<T, Events...>, "SystemAccessor::event : this event is not declared in this system's event list");
    return _context.event<T>();
}
