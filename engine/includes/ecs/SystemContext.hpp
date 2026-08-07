#pragma once

#include "Query.hpp"
#include "Registry.hpp"
// #include "ecs/Entity.hpp"
#include "Command.hpp"
#include "Resource.hpp"
// #include <optional>

namespace ecs {

    class SystemContext {
    public:
        SystemContext(registry &reg);

        // Get an iterator over a set of components
        template<typename... Components>
        Query<Components...> query();

        // Get a class to manipulate
        Command &command();

        // Get a compoenent of a specific entity
        template<typename T>
        std::optional<T>& get(ecs::entity);
        bool is_valid(ecs::entity e);


        // --- Resource --- //
        template<typename T>
        Resource<T> resource();
        template<typename T>
        const Resource<T> resource() const;
        template<typename T, typename... Args>
        Resource<T> add_resource(Args &&...);

        // Commands commands();

    private:
        registry& _registry;
        Command _command;
    };
}

#include "SystemContext.tpp"
