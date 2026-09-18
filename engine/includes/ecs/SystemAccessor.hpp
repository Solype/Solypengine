#pragma once

#include <type_traits>
#include "ecs/SystemContext.hpp"
#include "ecs/TypeList.hpp"
#include "ecs/Resource.hpp"

namespace ecs {

namespace detail {

template <typename T, typename... Pack>
inline constexpr bool is_one_of_v = std::disjunction_v<std::is_same<T, Pack>...>;

}

template <typename ComponentList, typename ResourceList = ecs::Resources<>>
class SystemAccessor;

template <typename... Components, typename... Resources>
class SystemAccessor<ecs::Components<Components...>, ecs::Resources<Resources...>> {
public:
    explicit SystemAccessor(SystemContext& con) : _context(con) {}

    template <typename... SpeComp>
    auto query()
    {
        static_assert((detail::is_one_of_v<SpeComp, Components...> && ...), "SystemAccessor::query : one of the required components is not declared in this system's component list");
        return _context.query<SpeComp...>();
    }

    template <typename T>
    auto &get(ecs::entity e)
    {
        static_assert(detail::is_one_of_v<T, Components...>, "SystemAccessor::get : this component is not declared in this system's component list");
        return _context.get<T>(e);
    }

    bool is_entity_valid(ecs::entity e)
    {
        return _context.is_valid(e);
    }

    template <typename T>
    ecs::Resource<T> resource()
    {
        static_assert(detail::is_one_of_v<T, Resources...>, "SystemAccessor::resource : this resource is not declared in this system's resource list");
        return _context.resource<T>();
    }

private:
    SystemContext& _context;
};

} // namespace ecs
