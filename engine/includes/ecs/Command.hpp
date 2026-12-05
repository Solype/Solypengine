#pragma once

#include "ecs/Entity.hpp"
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

    // Deferred like add_component: applied at flush, end of frame.
    template <typename T>
    void remove_component(entity e);

    // registry::unload_system<T>() / unload_component<T>(), for a feature
    // no longer needed, from inside a system: applied at flush, after
    // everything else, once every system of the phase is done (removing
    // one while it runs isn't safe).
    template <typename T>
    void unload_system();
    template <typename T>
    void unload_component();

private:
    friend registry;
    void flush();

    ecs::registry &_reg;
    std::mutex _mutex;
    std::list<std::function<void(ecs::registry &)>> _create_ops;
    std::list<entity> _to_delete;
    std::list<std::function<void(ecs::registry &)>> _unload_ops;
};

}

#include "templates/Command.tpp"
