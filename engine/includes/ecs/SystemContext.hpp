#pragma once

#include "Query.hpp"
#include "Registry.hpp"
#include "ecs/Entity.hpp"
#include <optional>

namespace ecs {

    template<typename T>
    class Resource {

        public:
            Resource(T*);
            T* get();
            const T* get() const;
            bool is_valid() const;

        private:
            T *_resource;
    };

    class Command {
    };

    class SystemContext {
    public:
        SystemContext(registry &reg);

        // Get an iterator over a set of components
        template<typename... Components>
        Query<Components...> query();

        // Get a compoenent of a specific entity
        template<typename T>
        std::optional<T>& get(ecs::entity);
        template<typename T, typename... Args>
        T& add(ecs::entity, Args &&...);
        template<typename T>
        T& force_get(ecs::entity);

        // Get a Specific resource;
        template<typename T>
        Resource<T> resource();
        template<typename T>
        const Resource<T> resource() const;

        // Commands commands();

    private:
        registry& _registry;
    };
}

#include "SystemContext.tpp"
