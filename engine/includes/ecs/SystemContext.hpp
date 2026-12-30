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
        // The same, only to read it.
        template<typename T>
        std::optional<T> const& read(ecs::entity);

        // The whole storage of one component type. Each get<T>() looks the
        // array up by type (a hash of the type's name) and checks the
        // entity: in a loop over many entities, fetch this once instead.
        template<typename T>
        sparse_array<T>& components();

        bool is_valid(ecs::entity e);
        ecs::entity entity_from_index(std::size_t index) const;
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
