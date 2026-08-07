#pragma once
#include "Command.hpp"
#include "ecs/Entity.hpp"
#include "ecs/Registry.hpp"
#include <cstdio>

template <typename... Components>
ecs::entity ecs::Command::create_entity(Components &&...comps)
{
    ecs::entity e = _reg.reserve_entity();

    _create_ops.push_back([e, args = std::make_tuple(std::move(comps)...)](ecs::registry &reg) {
        std::apply([&reg, e](auto&&... comps)
        {
            (reg.emplace_component<std::decay_t<decltype(comps)>>(e, std::forward<decltype(comps)>(comps)), ...);
        }, std::move(args));
    });

    return e;
}

template <typename T>
void ecs::Command::add_component(entity e, T component)
{
    _create_ops.emplace_back(
        [e, component = std::move(component)](registry& reg) mutable
        {
            reg.emplace_component<T>(e, std::move(component));
            printf("component added\n");
        });
}
