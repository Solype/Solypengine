#pragma once

#include <type_traits>
#include "ecs/Command.hpp"
#include "ecs/SystemContext.hpp"

namespace ecs {

namespace detail {

template <typename T, typename... Pack>
inline constexpr bool is_one_of_v = std::disjunction_v<std::is_same<T, Pack>...>;

}

template <typename... Components>
class SystemAccessor {
public:
    explicit SystemAccessor(SystemContext& con) : _context(con) {}

    template <typename... SpeComp>
    auto query()
    {
        static_assert((detail::is_one_of_v<SpeComp, Components...> && ...), "SystemAccessor::query : one of the required components is not declared in SystemAccessor<Components...>");
        return _context.query<SpeComp...>();
    }

    Command& command()
    {
        return _context.command();
    }

    template <typename T>
    auto &get(ecs::entity e)
    {
        static_assert(detail::is_one_of_v<T, Components...>, "SystemAccessor::get : this component is not declared in SystemAccessor<Components...>");
        return _context.get<T>(e);
    }

    bool is_entity_valid(ecs::entity e)
    {
        return _context.is_valid(e);
    }

private:
    SystemContext& _context;
};

} // namespace ecs
