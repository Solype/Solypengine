#pragma once

namespace ecs {

// Tag types grouping a system's declared component, resource and event
// dependencies, so BaseSystem/SystemAccessor can take three independent
// parameter packs: BaseSystem<Components<RdComp<A>, RWComp<B>>, Resources<C>,
// Events<D>>.
template<typename... Ts>
struct RdComp {};

template<typename... Ts>
struct RWComp {};

template<typename Read, typename Write>
struct Components;

template<typename... Rs, typename... Ws>
struct Components<RdComp<Rs...>, RWComp<Ws...>> {};

template<typename... Ts>
struct Resources {};

// Events<T...> lists ecs::Event<T> payload types (T itself, not
// ecs::Event<T>) — mirrors Resources<...>, but for the auto-reset event
// queues accessed through SystemAccessor::event<T>() instead of
// resource<T>(). See ecs::Event (Event.hpp) and registry::register_event.
template<typename... Ts>
struct Events {};

}
