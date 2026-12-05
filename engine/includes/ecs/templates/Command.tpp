#pragma once
#include "../Command.hpp"
#include "../Registry.hpp"
#include <tuple>
#include <type_traits>

template <typename... Components>
ecs::entity ecs::Command::create_entity(Components &&...comps)
{
    ecs::entity e = _reg.reserve_entity();

    auto op = [e, args = std::make_tuple(std::move(comps)...)](ecs::registry &reg) {
        std::apply([&reg, e](auto&&... comps)
        {
            (reg.emplace_component<std::decay_t<decltype(comps)>>(e, std::forward<decltype(comps)>(comps)), ...);
        }, std::move(args));
    };
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _create_ops.push_back(std::move(op));
    }

    return e;
}

template <typename T>
void ecs::Command::add_component(entity e, T component)
{
    auto op = [e, component = std::move(component)](registry& reg) mutable
    {
        reg.emplace_component<T>(e, std::move(component));
    };
    std::lock_guard<std::mutex> lock(_mutex);
    _create_ops.emplace_back(std::move(op));
}

template <typename T>
void ecs::Command::remove_component(entity e)
{
    auto op = [e](registry& reg) {
        reg.remove_component<T>(e);
    };
    std::lock_guard<std::mutex> lock(_mutex);
    _create_ops.emplace_back(std::move(op));
}

template <typename T>
void ecs::Command::unload_system()
{
    std::lock_guard<std::mutex> lock(_mutex);
    _unload_ops.emplace_back([](registry& reg) { reg.unload_system<T>(); });
}

template <typename T>
void ecs::Command::unload_component()
{
    std::lock_guard<std::mutex> lock(_mutex);
    _unload_ops.emplace_back([](registry& reg) { reg.unload_component<T>(); });
}
