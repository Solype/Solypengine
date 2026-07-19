#pragma once

#include "Query.hpp"
#include "QueryIterator.hpp"
#include "Registry.hpp"

namespace ecs {

    class registry;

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

    class SystemContext {
    public:
        SystemContext(registry &reg);

        template<typename... Components>
        Query<sparse_array<Components>...> query();

    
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

