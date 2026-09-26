#pragma once

#include "ecs/Entity.hpp"
#include <cstddef>
#include <functional>
#include <list>
#include <mutex>

namespace ecs {
class registry;

class Command {
public:
    explicit Command(registry& reg);

    template <typename... Components>
    entity create_entity(Components &&...args);

    void delete_entity(entity);

    template <typename T>
    void add_component(entity e, T component);

    // Runs func(entity, Components&...) once per entity that has every
    // one of Components — one task per entity, dispatched to
    // registry::foreach_pool() and run genuinely in parallel — then blocks
    // the calling thread until every one of them has finished. Meant for
    // repetitive, independent per-entity work (e.g. "cull anything past
    // this distance") that doesn't need to run in any particular order.
    //
    // func may freely call create_entity()/delete_entity()/add_component()
    // on this same Command from multiple entities' tasks at once — those
    // are mutex-protected. It must NOT touch another entity's components
    // (no cross-entity synchronization is done for you) or call foreach()
    // itself (every worker could end up blocked waiting on a nested batch
    // none of them is free to run).
    template <typename... Components, typename Func>
    void foreach(Func &&func);

    // The primitive foreach() is built on: runs func(i) once for every i
    // in [0, count), genuinely in parallel, blocking until all of them
    // finish. Useful when the parallel work isn't "one entity" but
    // something else indexable — e.g. one of a pre-collected list of
    // candidate pairs — and the caller is the one responsible for making
    // sure no two indices' func calls write to the same memory at once
    // (foreach() gets that for free per-entity; this doesn't).
    template <typename Func>
    void parallel_for(std::size_t count, Func &&func);

private:
    friend registry;
    void flush();

    ecs::registry &_reg;
    std::mutex _mutex;
    std::list<std::function<void(ecs::registry &)>> _create_ops;
    std::list<entity> _to_delete;
};

}

#include "templates/Command.tpp"
