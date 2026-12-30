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

        // func(entity, Components&...) for each entity of query<Components...>(),
        // on 4 threads (registry::kForeachThreads), this one included, each taking one of
        // kForeachShares equal shares of the list after another: more than there
        // are threads, as some cores are slower. Back once all are done. In no order.
        //
        // func only changes the components it is given: for any other entity, it
        // may only read what no call changes. A Command may be used from it, a
        // resource too (each access locks it: better taken before). It mustn't
        // call foreach() itself: all the threads could end up waiting for one.
        //
        // Under kForeachAlone entities, a plain loop on this thread: waking the
        // others takes 0.1 to 0.2 ms, longer than what they save (measured on
        // the poses). For a few additions each, it does with hundreds too.
        static constexpr std::size_t kForeachAlone = 50;
        static constexpr std::size_t kForeachShares = 16;
        template<typename... Components, typename Func>
        void foreach(Func &&func);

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
