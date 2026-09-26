#pragma once

#include "Query.hpp"
#include "Registry.hpp"
#include "Command.hpp"
#include "Resource.hpp"
#include "Event.hpp"
#include "ecs/Entity.hpp"

namespace ecs {

    class SystemContext {
    public:
        SystemContext(registry &reg);

        // Get an iterator over a set of components
        template<typename... Components>
        Query<Components...> query();

        // Get a compoenent of a specific entity
        template<typename T>
        std::optional<T>& get(ecs::entity) ;

        bool is_valid(ecs::entity e);
        std::size_t entity_count();

        // --- Resource --- //
        template<typename T>
        Resource<T> resource();
        template<typename T, typename... Args>
        Resource<T> add_resource(Args &&...);

        // --- Event --- //
        template<typename T>
        Resource<Event<T>> event();

    private:
        registry& _registry;
        Command _command;
    };
}

#include "templates/SystemContext.tpp"
