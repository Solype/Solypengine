#pragma once

#include <type_traits>
#include <utility>
#include "ecs/SystemContext.hpp"
#include "ecs/TypeList.hpp"
#include "ecs/Resource.hpp"
#include "ecs/Event.hpp"

namespace ecs {

namespace detail {

template <typename T, typename... Pack>
inline constexpr bool is_one_of_v = std::disjunction_v<std::is_same<T, Pack>...>;

}

template <typename ComponentList, typename ResourceList = ecs::Resources<>, typename EventList = ecs::Events<>>
class SystemAccessor;

template <typename... Read, typename... Write, typename... Resources, typename... Events>
class SystemAccessor<ecs::Components<ecs::RdComp<Read...>, ecs::RWComp<Write...>>, ecs::Resources<Resources...>, ecs::Events<Events...>> {
    // As the system may have it: const, unless it's in its RWComp.
    template <typename T>
    using Granted = std::conditional_t<detail::is_one_of_v<T, Write...>, T, T const>;

public:
    explicit SystemAccessor(SystemContext& con);

    // What is only in RdComp is given const by all of them: query, foreach,
    // get and components.

    template <typename... SpeComp>
    auto query();

    // query<SpeComp...>(), shared between threads: see SystemContext::foreach.
    template <typename... SpeComp, typename Func>
    void foreach(Func &&func);

    template <typename T>
    auto &get(ecs::entity e);

    // See SystemContext::components: for per-entity lookups in a loop.
    template <typename T>
    auto &components();

    bool is_entity_valid(ecs::entity e);
    // A bare index (a physics body id, a component array index) at its
    // current generation.
    ecs::entity entity_from_index(std::size_t index);
    std::size_t entity_count();

    template <typename T>
    ecs::Resource<T> resource();

    template <typename T>
    ecs::Resource<ecs::Event<T>> event();

private:
    SystemContext& _context;
};

} // namespace ecs

#include "templates/SystemAccessor.tpp"
