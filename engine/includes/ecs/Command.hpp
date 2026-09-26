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
